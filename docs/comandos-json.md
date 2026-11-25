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
| `abrir_garra` | `braco` | Usa `ABERTA_1` ou `ABERTA_2` |
| `fechar_garra` | `braco` | Usa `FECHADA_1` ou `FECHADA_2` |
| `repouso` | `braco` | Usa `REPOUSO` (braco 0) ou `REPOUSO_2` (braco 1) com a garra aberta |
| `iniciar` | Nenhum | Inicia o loop: os ciclos se repetem ate cancelar |
| `ciclo` | Nenhum | Executa um unico ciclo e para |
| `cancelar` | Nenhum | Termina o ciclo atual e para em repouso; parado, leva os bracos ao repouso |
| `parar` | Nenhum | Aborta: interrompe movimento e ciclo na hora e desliga a esteira |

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

`repouso` corresponde a `{MOVER, 0, {REPOUSO, ABERTA_1}, ...}` para o
primeiro braco e a `{MOVER, 1, {REPOUSO_2, ABERTA_2}, ...}` para o segundo. O movimento usa a velocidade e a rampa suave existentes;
o JSON nao adiciona o tempo de acomodacao `MOVIMENTO_MS` da sequencia.

Enquanto houver movimento ou ciclo em andamento, novos movimentos manuais
sao recusados com uma mensagem de controle ocupado. Os comandos nao sao
agendados: aguarde `Comando JSON: movimento concluido.` antes do proximo
movimento manual. `parar` entra na frente de qualquer evento pendente.
Tambem sao aceitos como texto simples: `i`/`iniciar`, `ciclo`,
`c`/`cancelar` e `p`/`parar`.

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
