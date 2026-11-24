# Edge IA - controle de bracos e esteira

Firmware em C para ESP32 com ESP-IDF 5.4.4 e FreeRTOS.
A entrada da aplicacao e `app_main()`. Servos usam PWM LEDC de 50 Hz;
Wi-Fi usa `esp_wifi` e MQTT usa `esp-mqtt`, a unica entrada de comandos.

## Compilar e gravar

Antes da primeira compilacao, copie `main/credenciais.exemplo.h` para
`main/credenciais.h` e preencha SSID e senha. Esse arquivo e ignorado pelo git.

Abra um terminal com o ambiente ESP-IDF exportado, ou use a extensao
ESP-IDF do VS Code. O alvo configurado e `esp32` e a porta atual e `COM6`.

```powershell
idf.py build
idf.py -p COM6 flash monitor
```

Se a pasta `build` tiver cache de outro gerador CMake, use uma pasta nova,
sem precisar apagar o build anterior:

```powershell
idf.py -B build/idf build
idf.py -B build/idf -p COM6 flash monitor
```

Use `Ctrl+]` para sair do monitor. O console opera a 115200 baud.
`sdkconfig.defaults` define tick FreeRTOS de 1 ms, flash de 4 MB e
particao de aplicacao de 1500 KB.

## Estrutura

| Arquivo ou pasta | Responsabilidade |
| --- | --- |
| `main/main.c` | Inicializacao, tarefas, poses, sequencia e controle dos atuadores |
| `main/Defines.h` | Topicos, pulsos PWM, tempos, poses e polaridade do rele |
| `main/credenciais.h` | SSID e senha do Wi-Fi (local, fora do git) |
| `main/servo/` | Driver de servo posicional com LEDC |
| `main/comandos/` | Parser e validacao dos comandos JSON |
| `main/mqtt/` | Cliente MQTT, conectado ao broker quando o Wi-Fi recebe IP |
| `main/wifi/` | Wi-Fi em modo estacao com reconexao automatica |
| `docs/` | Protocolo de comandos e datasheet |

## Tarefas e sincronizacao

- `taskControle`: prioridade 2, periodo de 10 ms. Processa comandos,
  interpola os angulos, avanca a sequencia e controla o rele. Depois da
  inicializacao, somente essa tarefa altera os atuadores.
- `taskLog`: prioridade 1. Esvazia a fila de saida: imprime no monitor
  serial e publica no MQTT, tanto o log quanto os comandos ao carrinho.
  Assim a tarefa de controle nunca bloqueia em rede.
- A tarefa interna do cliente MQTT recebe os comandos.

Comandos de iniciar/parar usam notificacoes FreeRTOS; parar prevalece se
ambos estiverem pendentes. Movimentos manuais usam fila de comandos por
valor. A fila de saida guarda ponteiros para textos estaticos e descarta
mensagens se estiver cheia.

Tempos e rampas usam `esp_timer_get_time()`, convertido para milissegundos.

## Montagem e calibracao

Os dois bracos estao ativos (`BRACOS_ATIVOS = 2`).

| Eixo | Braco 1 (GPIO / inicial) | Braco 2 (GPIO / inicial) |
| --- | --- | --- |
| Base | 18 / 90 | 14 / 90 |
| Ombro | 19 / 120 | 27 / 150 |
| Cotovelo | 23 / 90 | 26 / 50 |
| Garra | 12 / 90 | 25 / 90 |

Rele da esteira: GPIO 33, ativo em nivel baixo.
Os pulsos usados sao `SERVO_MIN_US` e `SERVO_MAX_US` em `main/Defines.h`.
A posicao fisica inicial nao e medida por este firmware: no boot os servos
vao direto ao angulo inicial configurado.

Atencao: GPIO 12 e pino de strapping da ESP32. Se estiver em nivel alto no
boot, a flash e configurada para 1,8 V e a placa nao inicia.

## Operacao

`i` ou `iniciar` pelo MQTT inicia um ciclo; `p` ou `parar` cancela o ciclo,
interrompe a rampa e desliga a esteira. Reposicione a montagem antes de
reiniciar um ciclo cancelado.

Sequencia: o braco 1 leva o cubo ate a esteira e volta ao repouso; a
esteira funciona por `ESTEIRA_MS` (6000 ms) e para; apos `ACOMODAR_MS` o
braco 2 retira o cubo da esteira e o entrega na saida.

Os comandos JSON permitem movimentos individuais e poses:
[protocolo e exemplos](docs/comandos-json.md).
`MOVIMENTO_MS` e `GARRA_MS` sao pausas apos o movimento; a velocidade da
rampa e configurada por `VELOCIDADE_GRAUS_S`.

## Rede e MQTT

O broker fica em `main/mqtt/mqtt.h` (`mqtt://192.168.10.110:1883`).
O cliente usa DHCP, reconexao MQTT a cada 5 segundos e keepalive de 15 s.

| Topico | Direcao | Conteudo |
| --- | --- | --- |
| `isatech/comando` | Recebe | JSON ou comandos de iniciar/parar, sem retain |
| `isatech/log` | Publica | Mensagens do controle |
| `isatech/carrinho` | Publica (QoS 1) | `Iniciar` ao desligar a esteira; `Finalizar` ao fim do ciclo |
| `isatech/status` | Publica, retido | `online` e Last Will `offline` |

```powershell
mosquitto_sub -h 192.168.10.110 -t "isatech/#" -v
```

## Validacao

A compilacao verifica o firmware e gera o binario. O funcionamento fisico
dos servos e do rele deve ser conferido na bancada apos gravar.
