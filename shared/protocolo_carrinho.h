#ifndef PROTOCOLO_CARRINHO_H
#define PROTOCOLO_CARRINHO_H

// Protocolo ESP-NOW entre a celula (bracos + fins de curso) e o carrinho.
// Incluido pelos dois firmwares: qualquer mudanca aqui exige regravar os dois.
//
// Quem decide e a celula: ela le os fins de curso P1 e P2 e manda o carrinho
// andar ou parar. O carrinho so aciona o motor, e para sozinho se:
//   - ficar CARRINHO_WATCHDOG_MS sem receber MOVER (a celula reenvia a cada
//     CARRINHO_MOVER_REENVIO_MS enquanto ele anda);
//   - o trajeto passar de CARRINHO_PERCURSO_MAX_MS.
// Assim, uma queda do radio nunca deixa o motor ligado.
//
// Pareamento e canal: a celula esta no canal do roteador (Wi-Fi STA). O
// carrinho nao conecta ao Wi-Fi: percorre os canais 1..CARRINHO_CANAL_MAX
// enviando PROCURA em broadcast ate a celula responder PRESENTE. Depois disso
// os dois conversam em unicast.
//
// Sequencia: cada comando novo da celula (MOVER ou PARAR) recebe um seq maior.
// MOVER repetido com o mesmo seq so renova o watchdog; um carrinho parado so
// volta a andar com um seq novo. Mensagens com seq antigo sao ignoradas.
// sessao e sorteada a cada boot da celula e zera o controle de seq.

#include <stdint.h>

#define CARRINHO_REDE   0x1A7Eu  // identifica as mensagens deste projeto
#define CARRINHO_VERSAO 1

#define CARRINHO_MOVER_REENVIO_MS  50     // celula -> carrinho, enquanto anda
#define CARRINHO_WATCHDOG_MS       250    // carrinho para sem MOVER por este tempo
#define CARRINHO_PERCURSO_MAX_MS   15000  // limite de um trajeto (os dois conferem)
#define CARRINHO_PRESENCA_MS       500    // celula -> carrinho, parado
#define CARRINHO_SEM_CONTATO_MS    2000   // sem mensagens: desconectado
#define CARRINHO_BUSCA_CANAL_MS    120    // tempo em cada canal durante a busca
#define CARRINHO_CANAL_MAX         13

typedef enum {
  MSG_PROCURA = 1,  // carrinho -> broadcast: procura a celula
  MSG_PRESENTE,     // celula -> carrinho: resposta a PROCURA e presenca periodica
  MSG_MOVER,        // celula -> carrinho: andar no sentido indicado
  MSG_PARAR,        // celula -> carrinho: parar ja
  MSG_ESTADO,       // carrinho -> celula: resposta a toda mensagem da celula
} TipoMsgCarrinho;

typedef enum {
  SENTIDO_P1 = 1,  // rumo ao fim de curso P1 (posicao inicial)
  SENTIDO_P2,      // rumo ao fim de curso P2
} SentidoCarrinho;

typedef enum {
  CARRINHO_PARADO = 0,
  CARRINHO_INDO_P1,
  CARRINHO_INDO_P2,
} EstadoCarrinho;

// Por que o carrinho parou da ultima vez.
typedef enum {
  PARADA_BOOT = 0,     // ainda nao andou
  PARADA_COMANDO,      // PARAR da celula
  PARADA_SEM_SINAL,    // watchdog: ficou sem MOVER
  PARADA_TEMPO,        // trajeto passou de CARRINHO_PERCURSO_MAX_MS
} MotivoParada;

typedef struct __attribute__((packed)) {
  uint16_t rede;     // CARRINHO_REDE
  uint8_t versao;    // CARRINHO_VERSAO
  uint8_t tipo;      // TipoMsgCarrinho
  uint16_t sessao;   // da celula; o carrinho devolve a mesma
  uint16_t seq;      // do comando; em ESTADO, o ultimo comando aceito
  uint8_t sentido;   // MOVER
  uint8_t estado;    // ESTADO: EstadoCarrinho
  uint8_t motivo;    // ESTADO: MotivoParada
} MsgCarrinho;

#endif // PROTOCOLO_CARRINHO_H
