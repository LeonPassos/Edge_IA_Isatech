# Edge IA - celula com bracos, esteira e carrinho

Firmware em C para ESP32 (ESP-IDF 5.4.4 e FreeRTOS) de uma celula didatica:

- **2 bracos roboticos** de 4 servos cada (base, ombro, cotovelo e garra);
- **1 esteira** acionada por rele;
- **1 carrinho** que anda entre dois fins de curso, P1 e P2, com ESP propria.

O repositorio tem dois firmwares: o da **celula** (bracos, esteira e fins de
curso), na raiz, e o do **carrinho**, em `carrinho/`. Os dois conversam por
ESP-NOW. A supervisao e feita por MQTT, a partir de um PC.

```
             MQTT (Wi-Fi)                      ESP-NOW
  PC  <----------------------->  ESP celula  <---------->  ESP carrinho
  comandos / log                 bracos, esteira,          motor (ponte H)
                                 botao, fins de curso
```

## Situacao do projeto

| Etapa | Situacao |
| --- | --- |
| Limpeza e remocao do sensor ultrassonico | Concluida |
| Modulos, maquina de estados e botao | Concluida |
| Poses e sequencia editaveis em tempo de execucao (NVS) | Concluida |
| Fins de curso, protocolo ESP-NOW e firmware do carrinho | Concluida, falta testar na bancada |
| Carrinho dentro do ciclo automatico | Pendente |
| Supervisao e economia de energia | Pendente |

Hoje o ciclo automatico ainda avisa o carrinho antigo por MQTT
(`isatech/carrinho`). O carrinho novo ja pode ser comandado manualmente
(veja [Carrinho](#carrinho)); a entrada dele no ciclo e a proxima etapa.

## Ciclo

Ciclo de fabrica (23 etapas, editavel com `set_sequence`):

1. Os dois bracos vao para o repouso.
2. O braco 1 pega o cubo e o deixa na esteira.
3. A esteira funciona por 6 s (`ESTEIRA_MS`) e para.
4. O braco 2 pega o cubo no fim da esteira e o entrega na saida.
5. Os bracos voltam ao repouso. Em modo loop, o ciclo recomeca.

Com o carrinho integrado, o objetivo e: o braco 1 pega o cubo no carrinho em
P1, o carrinho vai para P2 enquanto a esteira roda, o braco 2 coloca o cubo
no carrinho e o carrinho volta para P1.

## Primeiros passos

### 1. Credenciais

Copie `main/credenciais.exemplo.h` para `main/credenciais.h` e preencha o
SSID, a senha do Wi-Fi e o endereco do broker MQTT. Esse arquivo fica fora
do git. Sem ele, a celula nao compila.

### 2. Compilar e gravar a celula

Em um terminal com o ambiente ESP-IDF exportado (ou pela extensao ESP-IDF do
VS Code), na raiz do projeto:

```powershell
idf.py build
idf.py -p COM6 flash monitor
```

Se a pasta `build` tiver cache de outro gerador CMake, use outra pasta:
`idf.py -B build/idf build`.

### 3. Compilar e gravar o carrinho

Antes, confira os pinos do motor em `carrinho/main/Defines.h`.

```powershell
idf.py -C carrinho -B carrinho/build build
idf.py -C carrinho -B carrinho/build -p COMx flash monitor
```

Use `Ctrl+]` para sair do monitor (115200 baud). Nos dois projetos,
`sdkconfig.defaults` define tick de 1 ms, flash de 4 MB e particao de
aplicacao de 1500 KB.

### 4. Acompanhar pelo MQTT

```powershell
mosquitto_sub -h <ip-do-broker> -t "isatech/#" -v
mosquitto_pub -h <ip-do-broker> -t isatech/comando -m '{"action":"get_carrinho"}'
```

## Ligacoes

### ESP da celula

| Funcao | GPIO | Observacao |
| --- | --- | --- |
| Braco 1: base, ombro, cotovelo, garra | 18, 19, 23, 12 | GPIO 12 e strapping (ver abaixo) |
| Braco 2: base, ombro, cotovelo, garra | 14, 27, 26, 25 | |
| Rele da esteira | 33 | Ativo em nivel baixo |
| Botao | 32 | Entre o GPIO e o GND, pull-up interno |
| Fim de curso P1 (posicao inicial) | 5 | Contato NC entre o GPIO e o GND |
| Fim de curso P2 (entrega) | 17 | Contato NC entre o GPIO e o GND |

Angulos no boot (base, ombro, cotovelo, garra): braco 1 em 90, 90, 50 e 90;
braco 2 em 90, 90, 90 e 90 (`main/bracos/bracos.c`). A posicao fisica nao e
medida: no boot os servos vao direto a esses angulos. Os pulsos ficam em
`SERVO_MIN_US` e `SERVO_MAX_US` (`main/Defines.h`).

**Fins de curso:** livre (NC fechado) le nivel baixo; acionado le nivel alto.
Um fio solto tambem le nivel alto, entao e visto como acionado e o carrinho
nao anda para aquele lado. Se P1 e P2 aparecerem acionados juntos, a celula
acusa falha e bloqueia o carrinho. Para testar sem as chaves, ligue os GPIOs
5 e 17 ao GND. Com cabos longos no trilho, use pull-up externo de 10 kOhm
para 3,3 V.

**Cuidados com os pinos:**

- GPIO 12 e strapping: se estiver em nivel alto no boot, a flash e
  configurada para 1,8 V e a placa nao inicia.
- GPIO 17 nao esta disponivel em modulos WROVER (usado pela PSRAM).
- Botao com fio longo: resistor de 10 kOhm para 3,3 V e capacitor de 100 nF
  para o GND reduzem ruido.

### ESP do carrinho

Ponte H dupla L9110S ou HG7881. Pinos provisorios, a ajustar em
`carrinho/main/Defines.h`:

| Funcao | GPIO |
| --- | --- |
| Motor A (IA, IB) | 25, 26 |
| Motor B (IA, IB) | 27, 33 (`GPIO_NUM_NC` se houver um so motor) |

`MOTOR_INVERTIDO` troca o sentido; `MOTOR_VELOCIDADE_PCT` (60%) define a
velocidade em regime. Velocidade menor faz o carrinho passar menos do fim de
curso.

## Operacao

| Botao (GPIO 32) | MQTT | Efeito |
| --- | --- | --- |
| 1 toque | `i` / `iniciar` | Inicia o loop: os ciclos se repetem |
| 2 toques | `c` / `cancelar` | Termina o ciclo atual e para em repouso. Parado: leva os bracos ao repouso |
| Segurar 2 s | `p` / `parar` | Aborta na hora: para bracos e carrinho e desliga a esteira |
| - | `ciclo` | Executa um unico ciclo |

Um toque confirma depois de 400 ms sem segundo toque. Um `iniciar` durante um
cancelamento pendente desfaz o cancelamento. Depois de abortar, reposicione a
montagem antes de reiniciar.

Os demais comandos sao JSON, publicados em `isatech/comando`. A referencia
completa esta em [docs/comandos-json.md](docs/comandos-json.md).

| Grupo | Comandos |
| --- | --- |
| Movimento manual | `mexer_base`, `mexer_ombro`, `mexer_cotovelo`, `mexer_garra`, `abrir_garra`, `fechar_garra`, `repouso` |
| Poses | `get_position`, `set_position` |
| Sequencia | `get_sequence`, `set_sequence` (inserir, remover, mover, restaurar) |
| Carrinho | `carrinho_p1`, `carrinho_p2`, `carrinho_parar`, `get_carrinho` |

Leituras (`get_*`) e `carrinho_parar` respondem a qualquer momento. Os
comandos que alteram algo so sao aceitos com a celula parada.

## Calibrar poses sem regravar

Os angulos das poses e a ordem das etapas ficam na NVS. Para ajustar uma
pose:

```json
{"action":"mexer_ombro","braco":0,"angulo":110}
{"action":"get_position","braco":0}
{"action":"set_position","braco":0,"pose":"acima_cubo","atual":true}
```

1. Leve o braco ao ponto certo com os comandos `mexer_*`.
2. Confira os angulos com `get_position`.
3. Grave na pose com `set_position` e `"atual": true`.

Para ver o ciclo com os angulos de cada etapa, use `get_sequence`. Para
voltar a ordem de fabrica sem perder a calibracao, use
`{"action":"set_sequence","op":"restaurar"}`. Depois de editar, teste com
`ciclo` antes de iniciar o loop.

`get_position` mostra o angulo comandado: os servos nao informam a posicao
real.

## Carrinho

A celula decide; o carrinho so aciona o motor.

- **Pareamento:** o carrinho nao conecta ao Wi-Fi. Ele procura a celula nos
  canais 1 a 13 e se pareia sozinho, sem MAC configurado.
- **Parada no destino:** a celula le os fins de curso a cada 5 ms e manda
  parar no primeiro contato do destino.
- **Seguranca:** enquanto o carrinho anda, a celula repete a ordem a cada
  50 ms. O carrinho para sozinho se ficar 250 ms sem ela ou se o trajeto
  passar de 15 s. Uma queda do radio nao deixa o motor ligado.
- **Falhas registradas no log:** sem conexao, P1 e P2 acionados juntos,
  trajeto acima de 15 s e carrinho sem resposta por 1 s.

Na celula, a economia de energia do Wi-Fi fica desligada para nao perder
mensagens do carrinho. O protocolo esta em `shared/protocolo_carrinho.h`;
qualquer mudanca nele exige regravar os dois firmwares.

## Rede e MQTT

O broker e `MQTT_BROKER_URI`, em `main/credenciais.h`. A celula usa DHCP,
reconecta ao MQTT a cada 5 s e usa keepalive de 15 s.

| Topico | Direcao | Conteudo |
| --- | --- | --- |
| `isatech/comando` | Recebe | Comandos de texto ou JSON, sem retain |
| `isatech/log` | Publica | Mensagens e respostas da celula |
| `isatech/status` | Publica, retido | `online`, e `offline` pelo Last Will |
| `isatech/carrinho` | Publica (QoS 1) | Carrinho antigo: `Iniciar` e `Finalizar`. Sai na integracao do carrinho novo |

## Arquitetura

### Pastas

| Caminho | Responsabilidade |
| --- | --- |
| `main/main.c` | Inicializacao dos modulos, na ordem segura |
| `main/celula/` | Maquina de estados: ciclo, loop, cancelamento e comandos |
| `main/sequencia/` | Ciclo na NVS (`get_sequence`/`set_sequence`) |
| `main/posicoes/` | Biblioteca de poses por nome na NVS (`set_position`) |
| `main/bracos/` | Servos, interpolacao dos movimentos e `get_position` |
| `main/servo/` | Driver de servo com LEDC (50 Hz) |
| `main/esteira/` | Rele da esteira |
| `main/carrinho/` | Enlace ESP-NOW e parada nos fins de curso |
| `main/fimcurso/` | Leitura dos fins de curso P1 e P2 |
| `main/botao/` | Botao: 1 toque, 2 toques e toque longo |
| `main/supervisao/` | Traduz os comandos MQTT em eventos |
| `main/comandos/` | Parser e validacao dos comandos JSON |
| `main/eventos/` | Fila unica de eventos da maquina de estados |
| `main/saida/` | Fila e tarefa de log serial e publicacoes MQTT |
| `main/mqtt/`, `main/wifi/` | Cliente MQTT e Wi-Fi em modo estacao |
| `main/tipos.h` | Tipos compartilhados: `Pose`, `Etapa` |
| `main/Defines.h` | Pinos, topicos e tempos |
| `main/credenciais.h` | Wi-Fi e broker (local, fora do git) |
| `shared/` | Protocolo ESP-NOW comum a celula e ao carrinho |
| `carrinho/` | Firmware do carrinho (projeto ESP-IDF separado) |
| `docs/` | Comandos JSON e datasheet |

### Tarefas da celula

| Tarefa | Prioridade | Nucleo | Funcao |
| --- | --- | --- | --- |
| `Carrinho` | 6 | 1 | Le os fins de curso a cada 5 ms e mantem o enlace ESP-NOW |
| `Bracos` | 5 | 1 | Interpola os servos a cada 20 ms durante um movimento |
| `Celula` | 4 | 1 | Maquina de estados; dorme ate chegar um evento |
| `Botao` | 3 | 1 | Le o botao a cada 10 ms |
| `Saida` | 1 | - | Log serial e publicacoes MQTT |

Botao, MQTT, fim de movimento e fim de espera chegam como eventos na mesma
fila. Somente a tarefa `Celula` decide, e somente `Bracos` escreve nos
servos. `parar` entra na frente da fila. Cada movimento e cada espera tem um
identificador, para que a conclusao de algo ja abortado seja ignorada.
Nenhuma tarefa de controle espera pela rede.

## Problemas comuns

| Sintoma | Causa provavel |
| --- | --- |
| `credenciais.h: No such file or directory` | Falta criar `main/credenciais.h` (passo 1) |
| A placa da celula nao inicia | GPIO 12 em nivel alto no boot |
| `Falha: P1 e P2 acionados juntos` | Fim de curso desconectado ou fio rompido |
| `carrinho sem conexao ESP-NOW` | Carrinho desligado, ou a celula ainda sem Wi-Fi (o canal so fica fixo depois de conectar ao roteador) |
| Carrinho anda para o lado errado | `MOTOR_INVERTIDO` em `carrinho/main/Defines.h` |
| Carrinho passa muito do fim de curso | Reduza `MOTOR_VELOCIDADE_PCT` |

## Validacao

As duas compilacoes passam sem avisos no codigo do projeto. O funcionamento
fisico (servos, rele, botao, fins de curso e carrinho) deve ser conferido na
bancada depois de gravar.
