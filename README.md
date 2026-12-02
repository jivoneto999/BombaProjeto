# Controle de Nível de Caixa d'Água com ESP32 e FreeRTOS

![ESP32](https://img.shields.io/badge/Hardware-ESP32-E7352C?logo=espressif&logoColor=white)
![C++](https://img.shields.io/badge/Linguagem-C%2B%2B-00599C?logo=cplusplus&logoColor=white)
![FreeRTOS](https://img.shields.io/badge/RTOS-FreeRTOS-65A30D)
![PlatformIO](https://img.shields.io/badge/IDE-PlatformIO-F5822A?logo=platformio&logoColor=white)
![Firmware](https://img.shields.io/badge/Firmware-v1.1-blue)

Sistema embarcado de monitoramento e controle automático do nível de água de um reservatório, desenvolvido para a disciplina de **Software em Tempo Real**, do curso de Engenharia da Computação da **Universidade Federal do Ceará (UFC) — Campus Sobral**.

O projeto utiliza um ESP32, um sensor ultrassônico HC-SR04, LEDs indicadores, um módulo relé e um buzzer. O firmware, escrito em C++ com o framework Arduino e FreeRTOS, divide a aquisição, o controle, a supervisão e a telemetria em tarefas concorrentes com diferentes prioridades.

Na bancada, o módulo relé representa o acionamento de uma bomba de abastecimento. Uma interface supervisória web, mantida em um repositório separado, recebe a telemetria do ESP32 pela porta USB e apresenta uma representação animada do sistema.

> **Escopo deste repositório:** hardware, montagem eletrônica, firmware embarcado e experimentos de tempo real. A bomba hidráulica é simulada pelo acionamento do relé; não foi ensaiada uma bomba real conectada à rede elétrica.
 
## Conceito no Wokwi

Conceito do projeto montado no Wokwi

https://wokwi.com/projects/481261069067282433


## Sumário

- [Objetivos](#objetivos)
- [Arquitetura do sistema](#arquitetura-do-sistema)
- [Componentes](#componentes)
- [Pinagem e montagem](#pinagem-e-montagem)
- [Instalação e execução](#instalação-e-execução)
- [Lógica de funcionamento](#lógica-de-funcionamento)
- [Arquitetura FreeRTOS](#arquitetura-freertos)
- [Telemetria serial](#telemetria-serial)
- [Testes e resultados](#testes-e-resultados)
- [Problemas encontrados e soluções](#problemas-encontrados-e-soluções)
- [Integração com a interface web](#integração-com-a-interface-web)
- [Limitações e trabalhos futuros](#limitações-e-trabalhos-futuros)
- [Contexto acadêmico e referências](#contexto-acadêmico-e-referências)

## Objetivos

- Medir periodicamente a distância entre o sensor e a superfície da água.
- Converter a distância em percentual de preenchimento do reservatório.
- Acionar e desligar automaticamente a bomba de abastecimento por meio de histerese.
- Indicar nível baixo, operação normal e condições críticas com LEDs.
- Emitir alarme sonoro em caso de transbordamento ou falha confirmada do sensor.
- Desligar preventivamente a bomba em caso de leitura inválida ou falha interna detectada.
- Aplicar tarefas periódicas e orientadas a eventos, filas, mutex e grupos de eventos do FreeRTOS.
- Registrar telemetria e latências internas para análise experimental.

## Arquitetura do sistema

```mermaid
flowchart LR
    A[Sensor HC-SR04] -->|Distância| B[ESP32 / FreeRTOS]
    B -->|GPIO 23| C[Módulo relé]
    C -.-> D[Bomba representada na bancada]
    B --> E[LEDs verde, amarelo e vermelho]
    B --> F[Buzzer]
    B -->|USB serial 115200| G[Computador]
    G --> H[Monitor serial ou supervisório web]
```

O ESP32 é responsável por todas as decisões de controle. A interface web é um consumidor de telemetria, não um controlador da bomba. A operação embarcada não depende de navegador, internet, servidor ou banco de dados.

## Componentes

| Componente                                                  |          Quantidade | Função                                                       |
| ----------------------------------------------------------- | ------------------: | ------------------------------------------------------------ |
| Placa de desenvolvimento ESP32 (ESP32-D0WD-V3 na bancada)   |                   1 | Processamento e execução do FreeRTOS                         |
| Sensor ultrassônico HC-SR04                                 |                   1 | Medição de distância por tempo de voo do som                 |
| Módulo relé de dois canais, bobinas de 5 V (SRD-05VDC-SL-C) |                   1 | Representação do acionamento da bomba; somente IN1 utilizado |
| Buzzer de dois terminais (+ e −)                            |                   1 | Sinalização sonora de condições críticas                     |
| LED verde                                                   |                   1 | Operação normal                                              |
| LED amarelo                                                 |                   1 | Nível baixo                                                  |
| LED vermelho                                                |                   1 | Transbordamento ou falha confirmada                          |
| Resistor de 1 kΩ                                            |                   6 | Três para os LEDs e três para o divisor de tensão do ECHO    |
| Protoboard                                                  |                   1 | Montagem experimental sem solda                              |
| Jumpers                                                     | Conforme necessário | Interligações elétricas                                      |
| Cabo USB com dados                                          |                   1 | Alimentação da placa, gravação e telemetria                  |
| Objeto plano ou reservatório de teste                       |                   1 | Simulação da superfície da água                              |

### ESP32

A placa utilizada foi identificada no log como ESP32-D0WD-V3, com dois núcleos e frequência de CPU de 240 MHz. O firmware utiliza o núcleo 1 para as tarefas da aplicação. Os GPIOs trabalham com lógica de 3,3 V; não devem receber diretamente sinais de 5 V.

### HC-SR04

O sensor possui quatro terminais: VCC, TRIG, ECHO e GND. O ESP32 gera um pulso de aproximadamente 10 µs no TRIG e mede a duração do pulso de retorno no ECHO. O firmware utiliza um timeout de 30 ms para evitar espera indefinida quando não há retorno.

### Relé e buzzer

O relé permite representar a comutação da bomba sem que uma carga hidráulica real seja necessária. O buzzer fornece a indicação sonora de alerta. O circuito de acionamento de ambos precisa ser compatível com a tensão e a corrente disponíveis nos GPIOs do ESP32.

## Pinagem e montagem

| Componente   | Terminal     | Conexão no ESP32                         | Observação                                             |
| ------------ | ------------ | ---------------------------------------- | ------------------------------------------------------ |
| HC-SR04      | VCC          | 5 V (pino 5V/VIN compatível com a placa) | Verificar identificação da placa                       |
| HC-SR04      | GND          | GND                                      | Terra comum                                            |
| HC-SR04      | TRIG         | GPIO 5                                   | Saída de disparo                                       |
| HC-SR04      | ECHO         | GPIO 18                                  | Exclusivamente através do divisor de tensão            |
| LED verde    | Ânodo        | GPIO 25 via 1 kΩ                         | Cátodo no GND                                          |
| LED amarelo  | Ânodo        | GPIO 26 via 1 kΩ                         | Cátodo no GND                                          |
| LED vermelho | Ânodo        | GPIO 27 via 1 kΩ                         | Cátodo no GND                                          |
| Módulo relé  | IN1          | GPIO 23 via interface compatível         | IN2 não utilizado                                      |
| Módulo relé  | VCC / JD-VCC | Alimentação conforme o módulo            | Bobina de 5 V; validar lógica e jumper                 |
| Módulo relé  | GND          | GND de referência                        | Conforme topologia de acionamento                      |
| Buzzer       | +            | GPIO 22 via circuito adequado            | Acionamento direto somente se eletricamente compatível |
| Buzzer       | −            | GND                                      | Respeitar a polaridade                                 |

> **Segurança:** desligue o USB e outras fontes antes de alterar a montagem. Não conecte cargas diretamente aos GPIOs, não aplique 5 V às entradas do ESP32 e não utilize este protótipo em circuitos de rede elétrica. Uma aplicação real exige dimensionamento, proteção elétrica, isolamento e validação por profissional habilitado.

### 1. Alimentação e protoboard

Estabeleça o GND comum entre a placa e os periféricos que compartilham a referência lógica. Alimente o HC-SR04 pelo pino de 5 V apropriado da placa. Verifique a capacidade da alimentação antes de conectar os atuadores; se necessário, utilize uma fonte regulada adequada e o circuito de interface correspondente.

Os pinos VP/VN do ESP32 são entradas GPIO, não saídas de alimentação.

### 2. Divisor de tensão do ECHO

O HC-SR04 alimentado a 5 V pode apresentar um sinal ECHO próximo de 5 V. Para reduzir a tensão, foram utilizados três resistores de 1 kΩ: um no ramo superior e dois em série no ramo inferior.

```text
HC-SR04 ECHO (5 V)
       |
      [R1 1 kΩ]
       |
       +--------------------> GPIO 18 (aprox. 3,33 V)
       |
      [R2 1 kΩ]
       |
      [R3 1 kΩ]
       |
      GND
```

A tensão teórica no ponto de leitura é:

$$
V_{GPIO} = V_{ECHO}\frac{R_2+R_3}{R_1+R_2+R_3}
= 5\frac{2}{3} \approx 3{,}33\;V
$$

O divisor não deve ser conectado ao pino 3V3. O nó intermediário vai apenas ao GPIO 18. Os valores calculados são nominais; verifique a tensão real e as tolerâncias antes do uso. Não aplique 5 V diretamente ao GPIO.

### 3. LEDs

Repita a ligação abaixo para os três LEDs, alterando o GPIO de acordo com a tabela:

```text
GPIO ─── [1 kΩ] ─── Ânodo (+) LED Cátodo (−) ─── GND
```

O resistor limita a corrente. O terminal mais longo geralmente identifica o ânodo, mas confira a marcação do componente.

### 4. Módulo relé

O módulo utilizado possui entradas IN1 e IN2, alimentação VCC/GND e um conector auxiliar com JD-VCC. Na bancada foi utilizado o primeiro canal, com comando associado ao GPIO 23. Os contatos COM, NO e NC permaneceram sem carga real.

- A marcação SRD-05VDC-SL-C identifica a bobina de 5 V, não a polaridade da entrada lógica.
- O jumper VCC/JD-VCC une as alimentações em módulos que oferecem essa configuração. Não conecte VCC ao GND e não remova o jumper sem verificar o esquema do módulo.
- Confirme que a entrada aceita lógica de 3,3 V sem devolver tensão de 5 V ao GPIO. Use transistor, optoacoplador ou outro driver quando necessário.
- Determine se o circuito visto pelo GPIO é ativo em HIGH ou LOW. Essa informação é configurada no firmware.
- Um clique do relé pode ocorrer tanto ao ligar quanto ao desligar; verifique o indicador do canal e, se necessário, a continuidade dos contatos com o circuito de potência desenergizado.

### 5. Buzzer

Na montagem inicial, o terminal positivo foi associado ao GPIO 22 e o negativo ao GND. O firmware v1.1 disponível utiliza `digitalWrite()` para um buzzer ativo em nível alto.

Um buzzer ativo produz som com alimentação contínua adequada; um passivo normalmente exige PWM ou um sinal oscilante. Para acionamento direto, confirme a tensão nominal e a corrente do buzzer. Se a corrente exceder a capacidade adequada do GPIO ou se o componente exigir outra tensão, use um driver dimensionado. Para componentes indutivos, aplique proteção apropriada conforme o circuito.

O funcionamento sonoro foi confirmado ao final da montagem, mas o modelo exato do buzzer e a alteração final que solucionou o problema não foram registrados. Portanto, não se afirma que o componente seja ativo ou passivo apenas pela sua aparência.

## Instalação e execução

### Pré-requisitos

- Windows, Linux ou macOS com porta USB disponível.
- Visual Studio Code com extensão PlatformIO IDE.
- Cabo USB de dados, não somente de carregamento.
- Driver da interface USB-UART, quando necessário.

### 1. Instalar o driver USB-UART

A placa da bancada utilizava uma interface **Silicon Labs CP2102**.

1. Conecte o ESP32 ao computador via USB.
2. No Windows, abra o Gerenciador de Dispositivos e procure o dispositivo em **Portas (COM e LPT)**.
3. Se não for reconhecido, instale o driver CP210x VCP disponibilizado pela Silicon Labs: [CP210x USB to UART Bridge VCP Drivers](https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers).
4. Desconecte e reconecte a placa. Verifique o número da porta serial. No computador utilizado durante os testes, a porta foi **COM9**; esse número varia entre computadores.

Caso a placa utilize outro conversor USB-UART, como CH340, instale o driver correspondente em vez do CP210x. Em Linux/macOS, verifique permissões e identificação da porta conforme o sistema.

### 2. Preparar o PlatformIO

Abra a pasta do firmware no VS Code com a extensão [PlatformIO IDE](https://platformio.org/install/ide?install=vscode).

Estrutura típica de um projeto PlatformIO (ajuste aos nomes dos arquivos existentes neste repositório):

```text
.
├── platformio.ini
├── src/
│   └── main.cpp
└── README.md
```

O código usa o framework Arduino para ESP32; as APIs do FreeRTOS estão disponíveis no ambiente ESP32. Não é necessário instalar um RTOS separado.

Exemplo de configuração mínima para uma placa ESP32 Dev Module genérica (preserve o `board` e as versões já configuradas no projeto, se diferentes):

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200

build_flags =
    -D HABILITAR_RELE=0
    -D RELE_ATIVO_BAIXO=0
    -D HABILITAR_BUZZER=0
    -D MODO_CARGA=0
```

### 3. Compilar, gravar e monitorar

Execute no terminal do PlatformIO, na pasta do projeto:

```bash
pio run
pio run -t upload
pio device monitor -b 115200
```

Também é possível usar os botões **Build**, **Upload** e **Serial Monitor** do PlatformIO. Se a gravação não iniciar, verifique a porta, o cabo e a necessidade de utilizar o botão BOOT da placa conforme seu modelo.

Teste primeiro com os atuadores fisicamente desconectados. Verifique no serial o modelo da placa, a pinagem, os estados do sensor e os valores calculados.

### 4. Habilitar os atuadores

Os parâmetros de compilação permitem testar a lógica antes de acionar o hardware:

| Flag               | `0`                          | `1`                            |
| ------------------ | ---------------------------- | ------------------------------ |
| `HABILITAR_RELE`   | Saída da bomba inibida       | Acionamento habilitado         |
| `RELE_ATIVO_BAIXO` | Liga em HIGH                 | Liga em LOW                    |
| `HABILITAR_BUZZER` | Saída sonora inibida         | Alarme sonoro habilitado       |
| `MODO_CARGA`       | Tarefa de carga desabilitada | Tarefa experimental habilitada |

Após validar os circuitos e a polaridade, um exemplo de configuração para acionamento ativo em LOW é:

```ini
build_flags =
    -D HABILITAR_RELE=1
    -D RELE_ATIVO_BAIXO=1
    -D HABILITAR_BUZZER=1
    -D MODO_CARGA=0
```

Se o circuito for ativo em HIGH, mantenha `RELE_ATIVO_BAIXO=0`. A polaridade deve ser determinada considerando toda a interface entre o GPIO e o relé, não somente o módulo isolado.

**Importante:** as macros no `main.cpp` estão protegidas por `#ifndef`; por isso, as definições em `build_flags` prevalecem sobre os valores padrão do código. Após alterar as flags, salve, limpe, compile e grave novamente:

```bash
pio run -t clean
pio run
pio run -t upload
pio device monitor -b 115200
```

Exemplo esperado da inicialização após habilitar ambas as saídas:

```text
=== CONTROLE CAIXA D AGUA | Firmware v1.1 ===
ESP32: ESP32-D0WD-V3 | nucleos=2 | CPU=240 MHz
TRIG=5 ECHO=18 VERDE=25 AMARELO=26 VERMELHO=27 RELE=23 BUZZER=22
RELE=HABILITADO | BUZZER=HABILITADO | CARGA=0
Sistema iniciado - aguardando sensor
```

O texto `HABILITADO` indica a configuração compilada, não a comprovação física de funcionamento. Verifique os componentes na bancada antes de considerar a etapa concluída. `HABILITAR_RELE=0` mantém o GPIO no nível definido como desligado, mas não substitui a desconexão física se a polaridade ainda for desconhecida.

## Lógica de funcionamento

### Medição de distância e calibração

A distância é estimada utilizando a duração do eco em microssegundos e a velocidade aproximada do som:

$$
d = \frac{t_{eco}\cdot 0{,}0343}{2}
$$

O fator 2 corresponde à ida e à volta da onda sonora. O resultado é expresso em centímetros.

O percentual de nível é obtido pela interpolação linear:

$$
N = \frac{D_{vazia}-d}{D_{vazia}-D_{cheia}}\times100
$$

O resultado é limitado ao intervalo de 0% a 100%. A configuração inicial adotada na bancada foi:

| Parâmetro          |  Valor |
| ------------------ | -----: |
| `DIST_VAZIA_CM`    |  22 cm |
| `DIST_CHEIA_CM`    |   4 cm |
| `DIST_MIN_CM`      |   2 cm |
| `DIST_MAX_CM`      | 400 cm |
| `NIVEL_BAIXO`      |    30% |
| `NIVEL_DESLIGA`    |    85% |
| `NIVEL_TRANSBORDO` |    95% |

Para um reservatório diferente, meça a distância do sensor até a superfície nas condições vazia e cheia e ajuste `DIST_VAZIA_CM` e `DIST_CHEIA_CM`. A distância cheia deve respeitar a zona cega do sensor (o guia do firmware recomenda pelo menos 3 cm). A distância vazia deve ser maior que a cheia.

O percentual representa a altura relativa do nível, não necessariamente o volume de água: reservatórios com seção variável exigem uma conversão geométrica adicional.

### Controle com histerese

| Condição                    | Estado reportado    | LED      | Comando da bomba        | Buzzer habilitado |
| --------------------------- | ------------------- | -------- | ----------------------- | ----------------- |
| Aguardando leitura inicial  | `AGUARDANDO_SENSOR` | Apagados | Desligada               | OFF               |
| Nível abaixo de 30%         | `BAIXO`             | Amarelo  | Liga                    | OFF               |
| Nível de 30% a menos de 85% | `NORMAL`            | Verde    | Mantém comando anterior | OFF               |
| Nível de 85% a menos de 95% | `NORMAL`            | Verde    | Desliga                 | OFF               |
| Nível igual ou acima de 95% | `TRANSBORDO`        | Vermelho | Desliga                 | ON                |
| Falha confirmada            | `FALHA_SENSOR`      | Vermelho | Desliga                 | ON                |

Na primeira leitura inválida, a bomba já é desligada, mas o estado visual anterior permanece até que a falha seja confirmada (três leituras inválidas consecutivas) ou uma leitura válida permita reavaliar o estado. A falha por ausência de eventos ou saturação da fila tem tratamento próprio.

A histerese evita que pequenas oscilações próximas de um único limiar provoquem acionamentos repetidos:

```text
Enchimento:  0% ── LIGA ─────────── 85% ── DESLIGA ── 100%
Esvaziamento: 100% ── DESLIGADA ───── 30% ── LIGA abaixo de 30%
```

A bomba pode estar ligada ou desligada durante o estado NORMAL, dependendo do histórico. O LED verde, por si só, não indica o acionamento da bomba. O limite de 95% representa uma condição de alerta definida por software, não a comprovação de derramamento físico.

### Tratamento de falhas

- Saídas inicializadas em estado seguro assim que o firmware configura os pinos.
- Timeout de 30 ms na aquisição do eco.
- Desligamento da bomba desde a primeira leitura inválida.
- Alarme de falha após três leituras inválidas seguidas.
- Supervisão de atividade do sensor a cada 200 ms.
- Timeout de recepção de eventos pelo controle de 350 ms.
- Saturação da fila de controle sinalizada como falha persistente até reinicialização.
- Falha na criação dos recursos do FreeRTOS impede o início normal e sinaliza erro.

A proteção por software não garante o estado do GPIO durante reset, boot, perda de alimentação ou falha elétrica. Em uma implantação real, são necessários intertravamentos e estados seguros também em hardware.

## Arquitetura FreeRTOS

O firmware utiliza tarefas independentes, todas fixadas ao núcleo 1, com prioridades explícitas. O controle da bomba possui a maior prioridade entre as tarefas da aplicação.

| Tarefa         | Prioridade | Ativação                      | Responsabilidade                                                |
| -------------- | ---------: | ----------------------------- | --------------------------------------------------------------- |
| `TaskControle` |          5 | Por evento; timeout de 350 ms | Calcular nível, decidir estado, comandar bomba e medir latência |
| `TaskMonitor`  |          4 | 200 ms                        | Detectar ausência de atividade do sensor                        |
| `TaskAlarme`   |          3 | Por evento                    | LEDs, buzzer e mensagens de mudança de estado                   |
| `TaskSensor`   |          2 | 100 ms                        | Aquisição ultrassônica e publicação de eventos                  |
| `TaskLog`      |          1 | Resumo a cada 1000 ms         | Telemetria e registros de latência                              |
| `TaskCarga`    |          1 | Opcional                      | Ocupação artificial de CPU para ensaio sob carga                |

```mermaid
flowchart TD
    S[TaskSensor - P2 - 100 ms] --> Q[filaEventos]
    S -->|Bit de atividade| H[grupoSaude]
    H --> M[TaskMonitor - P4 - 200 ms]
    M -->|Evento de falha| Q
    Q --> C[TaskControle - P5]
    C -->|GPIO 23| R[Relé]
    C --> E[filaEstado]
    E --> A[TaskAlarme - P3]
    A --> B[LEDs e buzzer]
    C --> L[filaLog e filaLat]
    L --> T[TaskLog - P1]
    A --> X[mutexSerial]
    T --> X
    X --> U[USB serial]
```

### Comunicação entre tarefas

| Recurso       | Capacidade / tipo | Finalidade                                         |
| ------------- | ----------------- | -------------------------------------------------- |
| `filaEventos` | 8 eventos         | Aquisição e supervisão para o controle             |
| `filaEstado`  | 1 mensagem        | Último estado para LEDs e buzzer                   |
| `filaLog`     | 1 mensagem        | Último conjunto de dados para o resumo             |
| `filaLat`     | 16 registros      | Latências de entrada em estados críticos           |
| `mutexSerial` | Mutex             | Serialização de mensagens de log e alarme          |
| `grupoSaude`  | Event Group       | Inicialização, atividade do sensor e falha da fila |

Cada saída possui uma tarefa proprietária: `TaskControle` comanda a bomba e `TaskAlarme` controla os indicadores. O estado operacional é mantido localmente nas tarefas e transferido por mensagens; os handles dos recursos são globais, mas não são usados como variáveis de estado compartilhadas sem sincronização.

### Requisitos temporais

O desligamento em condições críticas é a função de maior criticidade. O sistema emprega escalonamento por prioridades e temporização periódica com `vTaskDelayUntil()`. A aquisição pode aguardar o eco por até 30 ms, por isso a supervisão e o controle possuem prioridades superiores à aquisição.

A tarefa de carga opcional ocupa a CPU por aproximadamente 50 ms, seguida de uma espera de 50 ms, para permitir comparação experimental com e sem carga. Isso não representa uma carga elétrica na bomba.

A implementação demonstra mecanismos de tempo real, mas as prioridades e as medições amostrais não constituem, sozinhas, prova de cumprimento de todos os prazos de pior caso. Essa análise exige medições e verificação de escalonabilidade adicionais.

## Telemetria serial

O firmware utiliza comunicação serial a **115200 baud**. O monitor apresenta a inicialização, mudanças de estado, resumos periódicos e latências internas.

Exemplos reais da etapa de bancada com os atuadores inibidos:

```text
RESUMO estado=NORMAL distancia=13.6cm nivel=46% pedido=LIGAR bomba=INIBIDA
RESUMO estado=NORMAL distancia=5.3cm nivel=93% pedido=DESLIGAR bomba=INIBIDA
LAT_US=20 causa=TRANSBORDO
RESUMO estado=TRANSBORDO distancia=4.0cm nivel=100% pedido=DESLIGAR bomba=INIBIDA
RESUMO estado=NORMAL distancia=8.5cm nivel=75% pedido=DESLIGAR bomba=INIBIDA
```

| Campo       | Significado                                                |
| ----------- | ---------------------------------------------------------- |
| `estado`    | Estado lógico do sistema                                   |
| `distancia` | Distância em centímetros ou `INVALIDA`                     |
| `nivel`     | Percentual arredondado para exibição ou `INVALIDO`         |
| `pedido`    | Comando solicitado: `LIGAR` / `DESLIGAR`                   |
| `bomba`     | Estado lógico da saída: `LIGADA`, `DESLIGADA` ou `INIBIDA` |
| `LAT_US`    | Intervalo interno medido em microssegundos                 |
| `causa`     | Evento crítico que motivou o registro de latência          |

Os campos da bomba não constituem leitura de corrente, posição dos contatos ou confirmação de fluxo hidráulico. A telemetria de latência também pode perder registros caso a fila correspondente fique cheia.

## Testes e resultados

### Teste funcional de bancada

Utilize um objeto plano posicionado perpendicularmente ao sensor para representar a superfície da água. Aproxime ou afaste o objeto gradualmente, mantendo o sensor dentro da faixa de medição.

| Ensaio               | Estímulo                               | Resultado esperado                                                                  |
| -------------------- | -------------------------------------- | ----------------------------------------------------------------------------------- |
| T1 — Nível baixo     | Objeto próximo a 22 cm                 | LED amarelo e comando de ligar                                                      |
| T2 — Enchimento      | Aproximar até cerca de 13 cm           | LED verde, bomba mantém comando de ligar                                            |
| T3 — Desligamento    | Aproximar até cerca de 6,7 cm ou menos | Bomba desliga ao atingir 85%                                                        |
| T4 — Transbordamento | Aproximar até cerca de 4 cm            | LED vermelho, bomba desligada, buzzer ativo                                         |
| T5 — Histerese       | Afastar até cerca de 13 cm após T4     | LED verde, bomba permanece desligada                                                |
| T6 — Falha do sensor | Provocar ausência de eco válido        | Desligamento imediato ao receber primeira leitura inválida; alerta após confirmação |
| T7 — Recuperação     | Restabelecer alvo e leitura válida     | Reavaliação do estado e do comando                                                  |
| T8 — Carga de CPU    | Recompilar com `MODO_CARGA=1`          | Comparar latências e verificar prazos sob carga                                     |
| T9 — Supervisório    | Conectar o navegador via USB           | Indicadores virtuais seguem a telemetria                                            |

Os identificadores acima organizam um roteiro proposto para reprodução; não representam uma campanha de testes formal integralmente executada.

### Resultados observados

| Distância registrada | Nível registrado | Estado / observação                              |
| -------------------: | ---------------: | ------------------------------------------------ |
|              13,6 cm |           46–47% | NORMAL; pedido de ligar preservado               |
|               5,3 cm |              93% | NORMAL; pedido de desligar                       |
|               4,0 cm |             100% | TRANSBORDO; pedido de desligar                   |
|               8,5 cm |              75% | NORMAL; pedido de desligar preservado            |
|       Sem eco válido |         Inválido | Falha do sensor em episódios de perda de leitura |

Os registros numéricos acima foram obtidos durante a etapa com o relé e o buzzer inibidos. Posteriormente, foi confirmado qualitativamente o funcionamento do relé, do alarme sonoro e da integração com o painel web. A montagem não incluiu uma bomba hidráulica real.

### Latência interna registrada

| Evento          |     Latência | Ocorrências no log analisado |
| --------------- | -----------: | ---------------------------: |
| Falha do sensor |        18 µs |                           28 |
| Falha do sensor |        22 µs |                            1 |
| Transbordamento |        20 µs |                            1 |
| **Total**       | **18–22 µs** |                       **30** |

A latência corresponde ao intervalo entre a detecção do evento pelo produtor e a execução da ação de controle (escrita ou manutenção segura do GPIO). Para uma falha de leitura, não inclui as leituras anteriores necessárias à confirmação. Não abrange o período de amostragem, todo o tempo de detecção ultrassônica, a resposta mecânica do relé ou o tempo de parada de uma bomba real.

Os resultados são uma amostra da bancada, não um limite superior comprovado. O teste sob carga, a medição física ponta a ponta e o levantamento do pior caso permanecem como etapas de validação.

## Problemas encontrados e soluções

| Problema                                          | Diagnóstico / solução                                                                                                                                                                                                   |
| ------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Sensor indicava `FALHA_SENSOR` sem alvo próximo   | A ausência de eco válido e as reflexões distantes provocavam leituras intermitentes. A aproximação de um objeto plano permitiu verificar a calibração e estabilizar a medição na faixa da bancada.                      |
| Relé não acionava apesar das alterações no código | `platformio.ini` continha `-D HABILITAR_RELE=0`. As flags prevaleciam sobre os valores protegidos por `#ifndef`. A habilitação correta e a recompilação permitiram o acionamento.                                       |
| Dúvida sobre a polaridade do relé                 | A saída pode ser ativa em LOW ou HIGH. A flag `RELE_ATIVO_BAIXO` precisa corresponder ao circuito efetivamente montado. Verificar LED do canal e não somente o clique.                                                  |
| Buzzer não emitia som inicialmente                | Investigaram-se a inibição pelas flags, a polaridade, a tensão/corrente e a possibilidade de buzzer passivo necessitando PWM. O som foi confirmado posteriormente, mas a correção final específica não foi documentada. |
| Navegador não conseguia abrir a COM9              | A porta foi reconhecida como CP2102, mas a abertura falhou inicialmente. Foi orientado fechar o monitor serial do PlatformIO antes de conectar pela página; a integração funcionou na tentativa posterior.              |

Se o sensor continuar apresentando falhas, confira alimentação, terra comum, divisor do ECHO, posicionamento do alvo e distância mínima. Se os atuadores não responderem, verifique a mensagem de inicialização, a compatibilidade elétrica e a polaridade. Não substitua essas verificações por tentativas de alimentar o GPIO com tensão superior a 3,3 V.

## Integração com a interface web

Como extensão do protótipo, foi desenvolvido um monitor interativo que funciona como uma representação digital simplificada do reservatório. O projeto web possui documentação própria em um repositório separado.

```text
ESP32 → USB / CP2102 → Porta serial → Web Serial API → Painel animado
```

A interface interpreta os registros `RESUMO` e `LAT_US`, atualizando o nível da água, a bomba simulada, os LEDs e os alertas. Não é necessário alterar o firmware para transmitir esses dados.

Para conectar o hardware ao painel, utilize um navegador desktop compatível com Web Serial, em localhost ou HTTPS, feche o monitor serial do PlatformIO, clique em **Conectar ESP32** e escolha a porta CP2102 correspondente. A conexão USB é local ao computador; publicar a página na internet não torna o dispositivo acessível remotamente.

O ESP32 continua executando a lógica de controle mesmo quando a página é fechada. Não são enviados comandos de controle pelo supervisório.

<!-- Adicione aqui o link do repositório ou do GitHub Pages do monitor web, quando desejar. -->

## Limitações e trabalhos futuros

- Melhorar a estabilidade do sensor com filtro de mediana e validação física da faixa útil do reservatório, preservando o desligamento preventivo em caso de falha.
- Implementar histerese adicional para alertas e critérios de recuperação de falha, se necessário.
- Realizar testes comparativos com `MODO_CARGA=0` e `MODO_CARGA=1` e analisar a escalonabilidade.
- Medir o tempo de resposta ponta a ponta com instrumentação e registrar o pior caso observado.
- Documentar o circuito final de acionamento do buzzer e do relé com seus componentes e tensões nominais.
- Adicionar realimentação independente de nível crítico, estado dos contatos ou fluxo da bomba.
- Em eventual aplicação real, desenvolver circuito de potência apropriado, proteção contra funcionamento a seco, intertravamentos e mecanismos de segurança independentes do firmware.
- Avaliar comunicação por Wi-Fi para monitoramento remoto, mantendo o controle local autônomo.

## Contexto acadêmico e referências

**Instituição:** Universidade Federal do Ceará — Campus Sobral  
**Curso:** Engenharia da Computação  
**Disciplina:** Software em Tempo Real  
**Ano:** 2026  
**Firmware documentado:** v1.1

<!-- Preencha com os nomes dos integrantes e do professor responsável. -->

Referências técnicas para reprodução e aprofundamento:

- [Espressif — Documentação Arduino-ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/)
- [FreeRTOS — Documentação](https://www.freertos.org/Documentation/)
- [PlatformIO — Documentação](https://docs.platformio.org/)
- [Silicon Labs — Drivers CP210x](https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers)
- [MDN — Web Serial API](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API)

---

Projeto acadêmico e experimental para estudo de sistemas embarcados, concorrência, escalonamento por prioridades, automação e monitoramento em tempo real.
