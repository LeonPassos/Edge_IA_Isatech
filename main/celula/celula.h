#ifndef CELULA_H
#define CELULA_H

#include "../main.h"

// Maquina de estados da celula (bracos + esteira). Cria a tarefa que consome
// a fila de eventos. Chamar depois de eventos_init(), saida_init(),
// esteira_init() e bracos_init().
esp_err_t celula_init(void);

#endif // CELULA_H
