# Edge IA - controle de bracos e esteira

Firmware em C para ESP32 com ESP-IDF 5.4.4 e FreeRTOS.
A entrada da aplicacao e `app_main()`. Servos usam PWM LEDC de 50 Hz;
Wi-Fi usa `esp_wifi` e MQTT usa `esp-mqtt`, a unica entrada de comandos.

## Compilar e gravar

Antes da primeira compilacao, copie `main/credenciais.exemplo.h` para
`main/credenciais.h` e preencha SSID, senha e o endereco do broker MQTT.
Esse arquivo e ignorado pelo git.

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
| `main/main.c` | Inicializacao dos modulos, na ordem segura |
| `main/celula/` | Maquina de estados: ciclo, loop, cancelamento e comandos manuais |
| `main/sequencia/` | Ciclo na NVS (`get_sequence`/`set_sequence`) e retorno ao repouso |
| `main/posicoes/` | Biblioteca de poses na NVS (`set_position`) |
| `main/tipos.h` | Tipos compartilhados: `Pose`, `Etapa` |
| `main/bracos/` | Servos, interpolacao dos movimentos e `get_position` |
| `main/esteira/` | Rele da esteira |
| `main/carrinho/` | Enlace ESP-NOW com o carrinho e parada nos fins de curso |
| `main/fimcurso/` | Leitura dos fins de curso P1 e P2 |
| `shared/` | Protocolo ESP-NOW comum a celula e ao carrinho |
| `carrinho/` | Firmware do carrinho (projeto ESP-IDF separado) |
| `main/botao/` | Botao fisico: 1 toque, 2 toques e toque longo |
| `main/supervisao/` | Traduz os comandos MQTT em eventos |
| `main/eventos/` | Fila unica de eventos consumida pela maquina de estados |
| `main/saida/` | Fila e tarefa de log serial e publicacoes MQTT |
| `main/servo/` | Driver de servo posicional com LEDC |
| `main/comandos/` | Parser e validacao dos comandos JSON |
| `main/mqtt/`, `main/wifi/` | Cliente MQTT e Wi-Fi em modo estacao |
| `main/Defines.h` | Topicos, pinos, tempos e polaridade do rele |
| `main/credenciais.h` | Wi-Fi e broker (local, fora do git) |
| `docs/` | Protocolo de comandos e datasheet |

## Tarefas e sincronizacao

| Tarefa | Prioridade | Nucleo | Funcao |
| --- | --- | --- | --- |
| `Carrinho` | 6 | 1 | Le os fins de curso a cada 5 ms e mantem o enlace ESP-NOW |
| `Bracos` | 5 | 1 | Interpola os servos a cada 20 ms durante um movimento; ociosa, dorme |
| `Celula` | 4 | 1 | Maquina de estados; dorme ate chegar um evento |
| `Botao` | 3 | 1 | Le o botao a cada 10 ms (debounce e contagem de toques) |
| `Saida` | 1 | - | Log serial e publicacoes MQTT |

Botao, MQTT, fim de movimento e fim de espera chegam todos como eventos na
mesma fila; somente a tarefa `Celula` decide e somente `Bracos` escreve nos
servos. `parar` entra na frente da fila. Cada movimento e cada espera tem um
identificador, para que a conclusao de algo ja abortado seja ignorada. As
esperas usam `esp_timer`. Nenhuma tarefa de controle publica em rede.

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

Fins de curso do carrinho, na ESP dos bracos: contato NC entre o GPIO e o
GND (pull-up interno). P1 (posicao inicial) no GPIO 5 e P2 (entrega) no
GPIO 17. Livre = nivel baixo; acionado ou fio rompido = nivel alto, entao um
fio solto e visto como fim de curso acionado e o carrinho nao anda para
aquele lado. Com os cabos do trilho longos, use pull-up externo de 10 kOhm
para 3,3 V. O GPIO 17 nao existe em modulos WROVER (usado pela PSRAM).

Atencao: GPIO 12 e pino de strapping da ESP32. Se estiver em nivel alto no
boot, a flash e configurada para 1,8 V e a placa nao inicia.

## Operacao

| Botao (GPIO 32) | MQTT | Efeito |
| --- | --- | --- |
| 1 toque | `i` / `iniciar` | Inicia o loop: os ciclos se repetem |
| 2 toques | `c` / `cancelar` | Termina o ciclo atual e para em repouso. Parado: leva os bracos ao repouso |
| Segurar 2 s | `p` / `parar` | Aborta na hora: para os bracos e desliga a esteira |
| - | `ciclo` | Executa um unico ciclo |

Um toque confirma depois de 400 ms sem segundo toque. Um `iniciar` durante
um cancelamento pendente desfaz o cancelamento. Depois de abortar,
reposicione a montagem antes de reiniciar.

Ligacao do botao: entre o GPIO 32 e o GND, sem resistor (pull-up interno).
Com fio longo, um resistor externo de 10 kOhm para 3,3 V e um capacitor de
100 nF para o GND reduzem ruido.

Sequencia: o braco 1 leva o cubo ate a esteira e volta ao repouso; a
esteira funciona por `ESTEIRA_MS` (6000 ms) e para; apos `ACOMODAR_MS` o
braco 2 retira o cubo da esteira e o entrega na saida.

Os comandos JSON permitem movimentos individuais e poses:
[protocolo e exemplos](docs/comandos-json.md). Os angulos das poses ficam na
NVS e sao calibrados em tempo de execucao com `set_position`; a ordem das
etapas e editada com `set_sequence`. Nada disso exige regravar o firmware.
`MOVIMENTO_MS` e `GARRA_MS` sao pausas apos o movimento; a velocidade da
rampa e configurada por `VELOCIDADE_GRAUS_S`.

## Rede e MQTT

O broker e definido por `MQTT_BROKER_URI` em `main/credenciais.h`.
O cliente usa DHCP, reconexao MQTT a cada 5 segundos e keepalive de 15 s.

| Topico | Direcao | Conteudo |
| --- | --- | --- |
| `isatech/comando` | Recebe | JSON ou comandos de iniciar/parar, sem retain |
| `isatech/log` | Publica | Mensagens do controle |
| `isatech/carrinho` | Publica (QoS 1) | Carrinho antigo: `Iniciar` ao desligar a esteira; `Finalizar` ao fim de cada ciclo. Sai na integracao com o carrinho ESP-NOW |
| `isatech/status` | Publica, retido | `online` e Last Will `offline` |

```powershell
mosquitto_sub -h <ip-do-broker> -t "isatech/#" -v
```

## Carrinho (ESP-NOW)

O carrinho tem firmware proprio em `carrinho/` e nao conecta ao Wi-Fi: ele
procura a celula nos canais 1 a 13 e se pareia sozinho (o canal e o do
roteador da celula). A celula le os fins de curso e manda andar ou parar; o
carrinho para sozinho se ficar 250 ms sem ordem ou se o trajeto passar de
15 s. Comandos de teste: `carrinho_p1`, `carrinho_p2`, `carrinho_parar` e
`get_carrinho` ([detalhes](docs/comandos-json.md)).

Na celula, a economia de energia do Wi-Fi fica desligada para nao perder
mensagens do carrinho.

```powershell
idf.py -C carrinho -B carrinho/build build flash monitor
```

Pinos do motor (ponte H L9110S/HG7881), sentido e velocidade ficam em
`carrinho/main/Defines.h`.

## Validacao

A compilacao verifica o firmware e gera o binario. O funcionamento fisico
dos servos, do rele e do botao deve ser conferido na bancada apos gravar.
