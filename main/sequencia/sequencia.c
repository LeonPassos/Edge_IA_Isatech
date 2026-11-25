#include "sequencia/sequencia.h"

#define TAMANHO(v) (sizeof(v) / sizeof((v)[0]))

// MOVER e GARRA: o tempo e a acomodacao contada depois do fim do movimento.
// Esteira: o tempo e contado a partir do inicio da etapa.
// O braco que nao recebe comando mantem sua ultima posicao.
static const Etapa CICLO[] = {
  {MOVER, 0, {REPOUSO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: repouso."},
  {MOVER, 1, {REPOUSO_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: repouso."},
  {MOVER, 0, {ACIMA_CUBO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: acima do cubo."},
  {MOVER, 0, {DESCER_PARA_CUBO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: descer para pegar."},
  {MOVER, 0, {PEGA_CUBO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: pegar cubo."},
  {GARRA, 0, {0, 0, 0, FECHADA_1}, GARRA_MS, "Braco 1: fechar garra."},
  {MOVER, 0, {ACIMA_CUBO, FECHADA_1}, MOVIMENTO_MS, "Braco 1: levantar cubo."},
  {MOVER, 0, {ACIMA_ESTEIRA_1, FECHADA_1}, MOVIMENTO_MS, "Braco 1: acima da esteira."},
  {MOVER, 0, {ENTREGA_ESTEIRA, FECHADA_1}, MOVIMENTO_MS, "Braco 1: baixar cubo."},
  {GARRA, 0, {0, 0, 0, ABERTA_1}, GARRA_MS, "Braco 1: soltar cubo."},
  {MOVER, 0, {ACIMA_ESTEIRA_1, ABERTA_1}, MOVIMENTO_MS, "Braco 1: levantar vazio."},
  {MOVER, 0, {REPOUSO, FECHADA_1}, MOVIMENTO_MS, "Braco 1: liberar esteira."},
  {LIGAR_ESTEIRA, 0, {0, 0, 0, 0}, ESTEIRA_MS, "Esteira ligada."},
  {DESLIGAR_ESTEIRA, 0, {0, 0, 0, 0}, ACOMODAR_MS, "Aguardando parada da esteira."},
  {MOVER, 1, {PARA_ESTEIRA_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: acima do cubo."},
  {MOVER, 1, {PEGA_CUBO_ESTEIRA_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: descer para pegar."},
  {GARRA, 1, {0, 0, 0, FECHADA_2}, MOVIMENTO_MS, "Braco 2: fechar garra."},
  {MOVER, 1, {ACIMA_ESTEIRA_2, FECHADA_2}, MOVIMENTO_MS, "Braco 2: levantar cubo."},
  {MOVER, 1, {ACIMA_ESTEIRA_2, FECHADA_2}, MOVIMENTO_MS, "Braco 2: acima da saida."},
  {MOVER, 1, {ENTREGA_SAIDA, FECHADA_2}, MOVIMENTO_MS, "Braco 2: baixar cubo."},
  {GARRA, 1, {0, 0, 0, ABERTA_2}, GARRA_MS, "Braco 2: soltar cubo."},
  {MOVER, 1, {PARA_ESTEIRA_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: levantar vazio."},
  {MOVER, 1, {REPOUSO_2, FECHADA_2}, MOVIMENTO_MS, "Braco 2: retornar."},
};

static const Etapa RETORNO[] = {
  {MOVER, 0, {REPOUSO, ABERTA_1}, MOVIMENTO_MS, "Retorno: braco 1 em repouso."},
  {MOVER, 1, {REPOUSO_2, ABERTA_2}, MOVIMENTO_MS, "Retorno: braco 2 em repouso."},
};

const Sequencia SEQ_CICLO = {CICLO, TAMANHO(CICLO)};
const Sequencia SEQ_RETORNO = {RETORNO, TAMANHO(RETORNO)};
