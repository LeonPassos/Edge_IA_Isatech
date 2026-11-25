#ifndef BOTAO_H
#define BOTAO_H

#include "../main.h"

// Botao em PIN_BOTAO, ligado ao GND (pull-up interno). Gera eventos:
//   1 toque              -> EVT_INICIAR_LOOP
//   2 toques             -> EVT_CANCELAR (termina o ciclo atual e para)
//   pressionar >= 2 s    -> EVT_ABORTAR  (para tudo imediatamente)
esp_err_t botao_init(void);

#endif // BOTAO_H
