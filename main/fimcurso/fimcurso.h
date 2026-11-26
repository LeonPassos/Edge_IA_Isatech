#ifndef FIMCURSO_H
#define FIMCURSO_H

#include "../main.h"

// Fins de curso do trilho do carrinho (P1 e P2), contato NC entre o GPIO e o
// GND, com pull-up interno:
//   repouso (NC fechado)        -> nivel baixo -> livre
//   acionado (NC aberto)        -> nivel alto  -> acionado
//   fio rompido ou desconectado -> nivel alto  -> acionado (falha segura)
esp_err_t fimcurso_init(void);

// Leitura direta, sem debounce. true = acionado (ou fio rompido).
void fimcurso_ler(bool *p1, bool *p2);

#endif // FIMCURSO_H
