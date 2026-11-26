# Controle dos servos por JSON e MQTT

Publique em `isatech/comando`, sem retain. As respostas chegam em
`isatech/log`. Envie um objeto JSON por mensagem, com ate 256 bytes.

```json
{"action":"mexer_ombro","braco":0,"angulo":90}
```

`braco` e opcional (padrao 0). O indice 0 identifica o primeiro braco;
1 identifica o segundo braco (`BRACOS_ATIVOS` em `main/main.c`).

| action | Campos adicionais | Resultado |
| --- | --- | --- |
| `mexer_base` | `braco`, `angulo` | Move somente a base |
| `mexer_ombro` | `braco`, `angulo` | Move somente o ombro |
| `mexer_cotovelo` | `braco`, `angulo` | Move somente o cotovelo |
| `mexer_garra` | `braco`, `angulo` | Move a garra para um angulo |
| `abrir_garra` | `braco` | Vai para a pose `garra_aberta` do braco |
| `fechar_garra` | `braco` | Vai para a pose `garra_fechada` do braco |
| `repouso` | `braco` | Vai para a pose `repouso` do braco, com a garra aberta |
| `get_position` | `braco` | Responde os angulos do braco neste instante |
| `set_position` | `braco`, `pose`, e `angulos`, `angulo` ou `atual` | Troca os angulos de uma pose existente (ver abaixo) |
| `get_sequence` | Nenhum | Lista o ciclo, etapa por etapa, com os angulos |
| `set_sequence` | `op` e campos da operacao | Edita o ciclo (ver abaixo) |
| `iniciar` | Nenhum | Inicia o loop: os ciclos se repetem ate cancelar |
| `ciclo` | Nenhum | Executa um unico ciclo e para |
| `cancelar` | Nenhum | Termina o ciclo atual e para em repouso; parado, leva os bracos ao repouso |
| `parar` | Nenhum | Aborta: interrompe movimento e ciclo na hora, desliga a esteira e para o carrinho |
| `carrinho_p1` | Nenhum | Leva o carrinho ate o fim de curso P1 (ver abaixo) |
| `carrinho_p2` | Nenhum | Leva o carrinho ate o fim de curso P2 |
| `carrinho_parar` | Nenhum | Para o carrinho; aceito em qualquer estado |
| `get_carrinho` | Nenhum | Conexao, estado do carrinho e fins de curso |

`angulo` e obrigatorio nas acoes `mexer_*`: inteiro entre 0 e 180,
tambem respeitando os limites configurados do servo. Os outros eixos
mantem a posicao. Campos desconhecidos, duplicados e tipos incorretos
sao rejeitados. Os nomes das acoes diferenciam maiusculas de minusculas.

Exemplos (publique cada linha separadamente, aguardando a conclusao):

```json
{"action":"abrir_garra","braco":0}
{"action":"fechar_garra","braco":0}
{"action":"repouso","braco":0}
{"action":"iniciar"}
{"action":"cancelar"}
{"action":"parar"}
```

O movimento manual usa a velocidade e a rampa suave existentes; o JSON nao
adiciona o tempo de acomodacao `MOVIMENTO_MS` da sequencia.

## Posicao atual: `get_position`

```json
{"action":"get_position","braco":0}
```

Resposta em `isatech/log`:

```json
{"braco":0,"base":90,"ombro":120,"cotovelo":90,"garra":20}
```

E o angulo comandado pelo firmware neste instante (durante um movimento, o
da ultima atualizacao, a cada 20 ms). Os servos nao informam a posicao real.

## Poses: `set_position`

Cada braco tem uma biblioteca de poses gravada na NVS. Poses de local guardam
base, ombro e cotovelo; as poses `garra_aberta` e `garra_fechada` guardam so a
garra. `set_position` troca os angulos de uma pose que ja existe; a mudanca
vale a partir da proxima etapa que usa a pose e continua apos reiniciar.

```json
{"action":"set_position","braco":0,"pose":"acima_cubo","angulos":[0,120,90]}
{"action":"set_position","braco":1,"pose":"garra_aberta","angulo":110}
{"action":"set_position","braco":0,"pose":"acima_cubo","atual":true}
```

Com `"atual":true` a pose recebe os angulos em que o braco esta agora. Para
calibrar: posicione o braco com `mexer_*` e envie `set_position` com
`"atual":true`.

| Braco 0 (fabrica) | Braco 1 (fabrica) |
| --- | --- |
| `repouso`, `garra_aberta`, `garra_fechada` | `repouso`, `garra_aberta`, `garra_fechada` |
| `acima_cubo`, `descer_para_cubo`, `pega_cubo` | `para_esteira`, `pega_cubo_esteira` |
| `acima_esteira`, `entrega_esteira` | `acima_esteira`, `entrega_saida` |

Os valores de fabrica ficam em `main/posicoes/posicoes.c` e valem enquanto a
pose nao for gravada. `set_position` so e aceito com o sistema parado.

## Sequencia: `get_sequence` e `set_sequence`

O ciclo tambem fica na NVS. `get_sequence` responde uma linha por etapa, com o
indice `i` usado nas edicoes:

```json
{"etapas":23}
{"i":2,"acao":"mover","braco":0,"pose":"acima_cubo","angulos":[0,120,90],"garra":"garra_aberta","angulo_garra":20,"tempo":1500}
{"i":5,"acao":"garra","braco":0,"garra":"garra_fechada","angulo_garra":90,"tempo":2500}
{"i":12,"acao":"ligar_esteira","tempo":6000}
```

Acoes de etapa:

| `acao` | Campos | Efeito |
| --- | --- | --- |
| `mover` | `braco`, `pose`, `garra`, `tempo`, `angulos` opcional | Vai ate a pose com a garra na pose de garra |
| `garra` | `braco`, `garra`, `tempo` | So a garra se move |
| `ligar_esteira` | `tempo` | Liga a esteira e espera |
| `desligar_esteira` | `tempo` | Desliga, envia `Iniciar` ao carrinho e espera |
| `esperar` | `tempo` (obrigatorio) | So espera |

`tempo` em ms (0 a 60000). Em `mover` e `garra` e a acomodacao depois do
movimento; sem `tempo`, valem 1500 (mover), 2500 (garra), 6000 (ligar) e 700
(desligar).

Operacoes de `set_sequence` (indices a partir de 0):

```json
{"action":"set_sequence","op":"mover","de":18,"para":15}
{"action":"set_sequence","op":"remover","indice":18}
{"action":"set_sequence","op":"inserir","indice":9,"etapa":{"acao":"mover","braco":0,"pose":"acima_cubo","garra":"garra_aberta"}}
{"action":"set_sequence","op":"inserir","indice":7,"etapa":{"acao":"mover","braco":0,"pose":"desvio","angulos":[40,130,100],"garra":"garra_fechada","tempo":800}}
{"action":"set_sequence","op":"inserir","indice":13,"etapa":{"acao":"esperar","tempo":500}}
{"action":"set_sequence","op":"restaurar"}
```

- `inserir` com `indice` igual ao total de etapas acrescenta no fim.
- Em `inserir`, uma etapa `mover` com `angulos` cria uma pose nova com aquele
  nome (ate 20 caracteres: minusculas, digitos e `_`; ate 16 poses por
  braco). Depois ela e ajustada com `set_position` como as outras. Se o nome
  ja existir, a etapa e recusada: envie sem `angulos` para reutilizar a pose.
- Uma pose criada e apagada quando nenhuma etapa a usa mais. As de fabrica
  nunca sao apagadas.
- `restaurar` volta ao ciclo de fabrica; os angulos das poses de fabrica
  gravados com `set_position` sao mantidos.
- Cada edicao e validada (pose existente no braco, tempo, ate 48 etapas) e so
  entao gravada. Edicao so com o sistema parado.
- O firmware nao detecta colisoes: depois de editar, teste com `ciclo` antes
  de deixar em loop.

Exemplo no PowerShell com o cliente Mosquitto instalado:

```powershell
mosquitto_sub -h <ip-do-broker> -t isatech/log
# Em outro terminal:
'{"action":"mexer_ombro","braco":0,"angulo":90}' | mosquitto_pub -h <ip-do-broker> -t isatech/comando -s
```

Os mesmos comandos de ciclo existem no botao (GPIO 32): 1 toque = `iniciar`,
2 toques = `cancelar`, segurar 2 s = `parar`.

A biblioteca `main/comandos/comando_json.h` expoe `comandoJsonParse(dados, tamanho,
&comando)`: recebe bytes com tamanho explicito, valida e devolve um
`ComandoJson` por valor. Ela nao acessa servos nem MQTT. O modulo
`main/supervisao/` valida o comando e o envia a fila de eventos; a maquina
de estados em `main/celula/` decide o que fazer.

## Carrinho: `carrinho_p1`, `carrinho_p2`, `carrinho_parar`, `get_carrinho`

Os fins de curso ficam na ESP dos bracos (P1 no GPIO 5, P2 no GPIO 17). O
carrinho tem uma ESP propria e recebe as ordens por ESP-NOW; o protocolo
esta em `shared/protocolo_carrinho.h`.

```json
{"action":"get_carrinho"}
{"action":"carrinho_p2"}
{"action":"carrinho_p1"}
{"action":"carrinho_parar"}
```

Resposta de `get_carrinho`:

```json
{"conectado":true,"estado":"parado","ultima_parada":"comando","p1":true,"p2":false,"falha_fim_curso":false}
```

| Campo | Valores |
| --- | --- |
| `estado` | `parado`, `indo_p1`, `indo_p2`; `desconectado` sem contato |
| `ultima_parada` | `boot`, `comando` (inclui chegada no fim de curso), `sem_sinal` (watchdog do carrinho), `tempo_maximo` |
| `p1`, `p2` | `true` = fim de curso acionado (ou fio rompido) |
| `falha_fim_curso` | `true` quando P1 e P2 estao acionados juntos |

Regras:

- `carrinho_p1` e `carrinho_p2` so com a celula parada (fora do ciclo).
- A celula para o carrinho no primeiro contato do fim de curso do destino
  (leitura a cada 5 ms) e registra `Carrinho chegou em P2.`
- O carrinho nao anda se: estiver sem conexao; ja estiver no destino; P1 e
  P2 estiverem acionados juntos (fio rompido ou desconectado).
- Trajeto com mais de 15 s, ou sem resposta do carrinho por 1 s: a celula
  para o carrinho e registra a falha.
- O carrinho tambem para sozinho se ficar 250 ms sem receber a ordem de
  andar (a celula a repete a cada 50 ms). Uma queda do radio nao deixa o
  motor ligado.
