/*
 * Controle de nivel de caixa d'agua em tempo real (ESP32 + FreeRTOS)
 * Disciplina: Software em Tempo Real (UFC Sobral)
 *
 * O que o sistema faz
 *   Um sensor ultrassonico mede a distancia ate a agua. O nivel em % liga e
 *   desliga a bomba com histerese, acende LEDs (verde, amarelo, vermelho) e
 *   toca um buzzer em transbordo ou falha. Se o sensor falha, a bomba desliga.
 *
 * Regra de projeto: nenhuma variavel global compartilhada entre tarefas.
 *   Cada recurso tem um unico dono:
 *     bomba .............. TaskControle
 *     LEDs e buzzer ...... TaskAlarme
 *     monitor serial ..... protegido por mutex (TaskAlarme e TaskLog usam)
 *   As tarefas conversam por filas e por um grupo de eventos.
 *
 * Tarefas (prioridade maior = mais urgente)
 *   TaskControle  5  por evento  decide e comanda a bomba (prazo rigido)
 *   TaskMonitor   4  200 ms      detecta sensor travado (prazo rigido)
 *   TaskAlarme    3  por evento  LEDs, buzzer e mensagens de estado
 *   TaskSensor    2  100 ms      mede a distancia, envia o evento
 *   TaskLog       1  1000 ms     resumo no serial e latencias medidas (brando)
 *   (TaskCarga    1  opcional    so com MODO_CARGA, para o teste sob carga)
 *
 * Por que o sensor fica abaixo do monitor e do alarme: e a tarefa mais longa
 * (ate 30 ms esperando o eco) e a unica que pode travar. Se ela travar, as
 * tarefas curtas e criticas continuam rodando e a falha e detectada. As
 * tarefas acima dela duram microssegundos, entao quase nao afetam a medicao.
 *
 * Latencia medida: do instante em que o sensor terminou a leitura ate o
 * instante em que o pino da bomba foi escrito. Sai no serial como LAT_US=...
 */
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"

// ---------------------------------------------------------------- ajustes --
// Pinos (os mesmos do guia do grupo)
const int PIN_TRIG = 5;
const int PIN_ECHO = 18;          // SO atraves do divisor de tensao 1k/2k
const int PIN_LED_VERDE = 25;
const int PIN_LED_AMARELO = 26;
const int PIN_LED_VERMELHO = 27;
const int PIN_BOMBA = 23;         // rele (ou LED no lugar da bomba)
const int PIN_BUZZER = 22;

#ifndef RELE_ATIVO_BAIXO
#define RELE_ATIVO_BAIXO 0        // 1 se o modulo de rele liga com nivel baixo
#endif
#ifndef MODO_CARGA
#define MODO_CARGA 0              // 1 liga a tarefa de carga (teste T6)
#endif

// MEDIR com a regua e preencher: distancia do sensor ate a agua com a caixa
// vazia e com a caixa cheia. A cheia nao pode ser menor que 3 cm.
const float DIST_VAZIA_CM = 22.0f;
const float DIST_CHEIA_CM = 4.0f;

const float DIST_MIN_CM = 2.0f;   // faixa valida do HC-SR04
const float DIST_MAX_CM = 400.0f;

const float NIVEL_BAIXO = 30.0f;        // abaixo disso a bomba liga
const float NIVEL_DESLIGA = 85.0f;      // a partir disso a bomba desliga
const float NIVEL_TRANSBORDO = 95.0f;   // a partir disso: desliga e alarme
const int LEITURAS_INVALIDAS_PARA_FALHA = 3;

const uint32_t PERIODO_SENSOR_MS = 100;
const uint32_t PERIODO_MONITOR_MS = 200;
const uint32_t PERIODO_LOG_MS = 1000;
const uint32_t TIMEOUT_ECO_US = 30000;

// ------------------------------------------------------------------ tipos --
enum TipoEvento : uint8_t { EVT_LEITURA, EVT_SENSOR_PARADO };
enum Estado : uint8_t { ST_NORMAL, ST_BAIXO, ST_TRANSBORDO, ST_FALHA };

struct Evento {            // Sensor e Monitor -> Controle
  TipoEvento tipo;
  uint32_t t_us;           // instante em que a condicao foi detectada
  float distCm;
  bool valida;
};
struct MsgEstado {         // Controle -> Alarme
  Estado estado;
  float nivel;
};
struct MsgLog {            // Controle -> Log
  Estado estado;
  float nivel;
  bool bombaLigada;
};
struct MsgLat {            // Controle -> Log
  uint32_t lat_us;
  Estado causa;
};

static const char *nomeEstado(Estado e) {
  switch (e) {
    case ST_NORMAL: return "NORMAL";
    case ST_BAIXO: return "BAIXO";
    case ST_TRANSBORDO: return "TRANSBORDO";
    default: return "FALHA_SENSOR";
  }
}

// ------------------------------------------------ objetos do FreeRTOS -----
// Sao so "enderecos" (handles), criados no setup e depois somente lidos.
static QueueHandle_t filaEventos;       // Sensor, Monitor -> Controle
static QueueHandle_t filaEstado;        // Controle -> Alarme
static QueueHandle_t filaLog;           // Controle -> Log
static QueueHandle_t filaLat;           // Controle -> Log
static SemaphoreHandle_t mutexSerial;   // protege o monitor serial
static EventGroupHandle_t grupoSaude;   // Sensor avisa que esta vivo
static const EventBits_t BIT_SENSOR_VIVO = (1 << 0);

// ------------------------------------------------------ pequenas funcoes ---
static void bombaLiga() { digitalWrite(PIN_BOMBA, RELE_ATIVO_BAIXO ? LOW : HIGH); }
static void bombaDesliga() { digitalWrite(PIN_BOMBA, RELE_ATIVO_BAIXO ? HIGH : LOW); }

static float nivelDeDistancia(float distCm) {
  float n = (DIST_VAZIA_CM - distCm) / (DIST_VAZIA_CM - DIST_CHEIA_CM) * 100.0f;
  if (n < 0.0f) n = 0.0f;
  if (n > 100.0f) n = 100.0f;
  return n;
}

// Mede uma vez. Bloqueia ate TIMEOUT_ECO_US no pior caso (sem eco).
static float medirDistanciaCm(bool *valida) {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long us = pulseIn(PIN_ECHO, HIGH, TIMEOUT_ECO_US);
  if (us == 0) {
    *valida = false;
    return 0.0f;
  }
  float d = (float)us * 0.0343f / 2.0f;
  *valida = (d >= DIST_MIN_CM && d <= DIST_MAX_CM);
  return d;
}

// Unico ponto de escrita no serial. Mutex com espera curta: se nao conseguir,
// a mensagem e descartada em vez de atrasar quem chamou.
static void logSerial(const char *texto) {
  if (xSemaphoreTake(mutexSerial, pdMS_TO_TICKS(100)) == pdTRUE) {
    Serial.print(texto);
    xSemaphoreGive(mutexSerial);
  }
}

// ----------------------------------------------------------------- tarefas --
// Le o sensor a cada 100 ms e manda o resultado para o controle.
static void TaskSensor(void *pv) {
  (void)pv;
  TickType_t ultimo = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&ultimo, pdMS_TO_TICKS(PERIODO_SENSOR_MS));
    Evento ev;
    ev.tipo = EVT_LEITURA;
    ev.distCm = medirDistanciaCm(&ev.valida);
    ev.t_us = micros();
    xEventGroupSetBits(grupoSaude, BIT_SENSOR_VIVO);
    xQueueSend(filaEventos, &ev, 0);
  }
}

// Se o sensor nao deu sinal de vida na ultima janela, avisa o controle.
static void TaskMonitor(void *pv) {
  (void)pv;
  TickType_t ultimo = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&ultimo, pdMS_TO_TICKS(PERIODO_MONITOR_MS));
    EventBits_t antes = xEventGroupClearBits(grupoSaude, BIT_SENSOR_VIVO);
    if ((antes & BIT_SENSOR_VIVO) == 0) {
      Evento ev;
      ev.tipo = EVT_SENSOR_PARADO;
      ev.distCm = 0.0f;
      ev.valida = false;
      ev.t_us = micros();
      xQueueSend(filaEventos, &ev, 0);
    }
  }
}

// Dono da bomba. Decide o estado e mede a propria latencia.
static void TaskControle(void *pv) {
  (void)pv;
  bool bombaLigada = false;
  int invalidas = 0;
  uint32_t ultimaLeituraUs = 0;  // ultima vez que o sensor respondeu
  Estado atual = ST_NORMAL;
  bombaDesliga();
  for (;;) {
    Evento ev;
    xQueueReceive(filaEventos, &ev, portMAX_DELAY);

    Estado novo = atual;
    float nivel = 0.0f;
    bool falha = false;

    if (ev.tipo == EVT_SENSOR_PARADO) {
      // Aviso atrasado: o sensor ja voltou a responder depois dele. Ignora.
      if (ultimaLeituraUs != 0 &&
          (uint32_t)(ev.t_us - ultimaLeituraUs) < PERIODO_MONITOR_MS * 1000UL) continue;
      falha = true;
    } else {
      ultimaLeituraUs = ev.t_us;
      if (!ev.valida) {
        if (++invalidas >= LEITURAS_INVALIDAS_PARA_FALHA) falha = true;
        else continue;  // ruido isolado: ignora e espera a proxima leitura
      } else {
        invalidas = 0;
      }
    }

    if (falha) {
      novo = ST_FALHA;
      bombaDesliga();
      bombaLigada = false;
    } else {
      nivel = nivelDeDistancia(ev.distCm);
      if (nivel >= NIVEL_TRANSBORDO) {
        novo = ST_TRANSBORDO;
        bombaDesliga();
        bombaLigada = false;
      } else if (nivel < NIVEL_BAIXO) {
        novo = ST_BAIXO;
        bombaLiga();
        bombaLigada = true;
      } else {
        novo = ST_NORMAL;
        if (nivel >= NIVEL_DESLIGA) {
          bombaDesliga();
          bombaLigada = false;
        }  // entre 30% e 85%: mantem o que estava (histerese)
      }
    }
    uint32_t t_fim = micros();

    if (novo != atual) {
      if (novo == ST_TRANSBORDO || novo == ST_FALHA) {
        MsgLat lat = { t_fim - ev.t_us, novo };
        xQueueSend(filaLat, &lat, 0);
      }
      MsgEstado me = { novo, nivel };
      xQueueSend(filaEstado, &me, 0);
      atual = novo;
    }
    MsgLog ml = { atual, nivel, bombaLigada };
    xQueueSend(filaLog, &ml, 0);  // se o log estiver lento, descarta: e brando
  }
}

// Dono dos LEDs e do buzzer.
static void TaskAlarme(void *pv) {
  (void)pv;
  for (;;) {
    MsgEstado m;
    xQueueReceive(filaEstado, &m, portMAX_DELAY);
    digitalWrite(PIN_LED_VERDE, m.estado == ST_NORMAL);
    digitalWrite(PIN_LED_AMARELO, m.estado == ST_BAIXO);
    digitalWrite(PIN_LED_VERMELHO, m.estado == ST_TRANSBORDO || m.estado == ST_FALHA);
    digitalWrite(PIN_BUZZER, m.estado == ST_TRANSBORDO || m.estado == ST_FALHA);
    char linha[80];
    snprintf(linha, sizeof(linha), "ESTADO=%s nivel=%.0f%%\n", nomeEstado(m.estado), m.nivel);
    logSerial(linha);
  }
}

// Prioridade baixa: resumo a cada segundo e latencias medidas.
static void TaskLog(void *pv) {
  (void)pv;
  MsgLog ultimo = { ST_NORMAL, 0.0f, false };
  TickType_t proximoResumo = xTaskGetTickCount() + pdMS_TO_TICKS(PERIODO_LOG_MS);
  for (;;) {
    MsgLog ml;
    while (xQueueReceive(filaLog, &ml, pdMS_TO_TICKS(50)) == pdTRUE) ultimo = ml;
    MsgLat lat;
    while (xQueueReceive(filaLat, &lat, 0) == pdTRUE) {
      char linha[80];
      snprintf(linha, sizeof(linha), "LAT_US=%lu causa=%s\n", (unsigned long)lat.lat_us, nomeEstado(lat.causa));
      logSerial(linha);
    }
    if ((int32_t)(xTaskGetTickCount() - proximoResumo) >= 0) {
      char linha[96];
      snprintf(linha, sizeof(linha), "RESUMO estado=%s nivel=%.0f%% bomba=%s\n",
               nomeEstado(ultimo.estado), ultimo.nivel, ultimo.bombaLigada ? "LIGADA" : "desligada");
      logSerial(linha);
      proximoResumo += pdMS_TO_TICKS(PERIODO_LOG_MS);
    }
  }
}

#if MODO_CARGA
// Ocupa a CPU por 50 ms a cada 100 ms, com a menor prioridade. Serve para mostrar que o desligamento da bomba nao piora sob carga.
static void TaskCarga(void *pv) {
  (void)pv;
  for (;;) {
    uint32_t ini = micros();
    while ((uint32_t)(micros() - ini) < 50000) { }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
#endif

// ------------------------------------------------------------------- setup --
// Todas as tarefas ficam no mesmo nucleo (1), para o comportamento ser
// previsivel e comparavel com a analise de um processador no Cheddar.
static bool criar(TaskFunction_t f, const char *nome, uint32_t pilha, UBaseType_t prio) {
  return xTaskCreatePinnedToCore(f, nome, pilha, NULL, prio, NULL, 1) == pdPASS;
}

void setup() {
  // Saidas em nivel seguro antes de qualquer outra coisa
  pinMode(PIN_BOMBA, OUTPUT);
  bombaDesliga();
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_AMARELO, OUTPUT);
  pinMode(PIN_LED_VERMELHO, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_LED_VERDE, LOW);
  digitalWrite(PIN_LED_AMARELO, LOW);
  digitalWrite(PIN_LED_VERMELHO, LOW);
  digitalWrite(PIN_BUZZER, LOW);

  Serial.begin(115200);

  filaEventos = xQueueCreate(8, sizeof(Evento));
  filaEstado = xQueueCreate(4, sizeof(MsgEstado));
  filaLog = xQueueCreate(16, sizeof(MsgLog));
  filaLat = xQueueCreate(16, sizeof(MsgLat));
  mutexSerial = xSemaphoreCreateMutex();
  grupoSaude = xEventGroupCreate();

  bool ok = filaEventos && filaEstado && filaLog && filaLat && mutexSerial && grupoSaude;
  ok = ok && criar(TaskControle, "Controle", 4096, 5);
  ok = ok && criar(TaskMonitor, "Monitor", 4096, 4);
  ok = ok && criar(TaskAlarme, "Alarme", 4096, 3);
  ok = ok && criar(TaskSensor, "Sensor", 4096, 2);
  ok = ok && criar(TaskLog, "Log", 4096, 1);
#if MODO_CARGA
  ok = ok && criar(TaskCarga, "Carga", 4096, 1);
#endif
  if (!ok) {
    // Sem as tarefas o sistema nao e seguro: bomba fica desligada e avisa
    digitalWrite(PIN_LED_VERMELHO, HIGH);
    Serial.println("ERRO: falha ao criar filas ou tarefas");
  } else {
    Serial.println("Sistema iniciado");
  }
}

void loop() {
  vTaskDelete(NULL);  // o trabalho todo e feito pelas tarefas
}
