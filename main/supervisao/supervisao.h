#ifndef SUPERVISAO_H
#define SUPERVISAO_H

#include "../main.h"

// Traduz as mensagens MQTT de TOPICO_COMANDO em eventos para a celula e
// inicia o cliente MQTT. Chamar depois de wifi_init_sta() e eventos_init().
esp_err_t supervisao_init(void);

#endif // SUPERVISAO_H
