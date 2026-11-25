#ifndef SEQUENCIA_H
#define SEQUENCIA_H

#include "../main.h"

typedef struct {
  const Etapa *etapas;
  size_t total;
} Sequencia;

// Ciclo completo: braco 1 -> esteira -> braco 2.
extern const Sequencia SEQ_CICLO;

// Leva os dois bracos ao repouso (posicao inicial do ciclo).
extern const Sequencia SEQ_RETORNO;

#endif // SEQUENCIA_H
