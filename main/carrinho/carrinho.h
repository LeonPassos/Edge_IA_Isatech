#ifndef CARRINHO_H
#define CARRINHO_H

#include "../main.h"
#include "protocolo_carrinho.h"

// Controle do carrinho pela celula: le os fins de curso, envia MOVER/PARAR por
// ESP-NOW e para o carrinho ao chegar no fim de curso do destino.
// Uma tarefa propria (prioridade 6) le os fins de curso a cada
// CARRINHO_PERIODO_MS, inclusive enquanto a celula executa o ciclo.

typedef struct {
  bool conectado;       // respondeu nos ultimos CARRINHO_SEM_CONTATO_MS
  bool movendo;         // a celula esta mandando o carrinho andar
  uint8_t sentido;      // SentidoCarrinho, valido com movendo
  bool p1, p2;          // fins de curso, com debounce
  bool falhaFimCurso;   // P1 e P2 acionados juntos: fio rompido ou desligado
  uint8_t estadoRemoto; // EstadoCarrinho informado pelo carrinho
  uint8_t motivoRemoto; // MotivoParada informado pelo carrinho
} SituacaoCarrinho;

// Depois de wifi_init_sta() e saida_init().
esp_err_t carrinho_init(void);

// Pedidos sao enfileirados; o resultado sai no log. Qualquer tarefa.
void carrinho_ir(SentidoCarrinho sentido);
void carrinho_parar(void);

void carrinho_situacao(SituacaoCarrinho *s);

const char *carrinho_nome_estado(uint8_t estado);
const char *carrinho_nome_motivo(uint8_t motivo);

#endif // CARRINHO_H
