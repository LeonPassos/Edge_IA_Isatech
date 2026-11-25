#ifndef ESTEIRA_H
#define ESTEIRA_H

#include "../main.h"

// Rele da esteira. Chamar apenas da tarefa da celula (e de app_main no boot).
esp_err_t esteira_init(void);
void esteira_ligar(void);
void esteira_desligar(void);
bool esteira_ligada(void);

#endif // ESTEIRA_H
