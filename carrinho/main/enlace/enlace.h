#ifndef ENLACE_H
#define ENLACE_H

#include <esp_err.h>
#include <stdint.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "protocolo_carrinho.h"

#define MAC_TAMANHO 6

typedef struct {
  uint8_t mac[MAC_TAMANHO];
  MsgCarrinho msg;
} Recebida;

// Wi-Fi em modo estacao sem conectar, so para o ESP-NOW. As mensagens validas
// da celula (PRESENTE, MOVER, PARAR) vao para fila, como Recebida.
esp_err_t enlace_init(QueueHandle_t fila);

// Muda para canal e envia PROCURA em broadcast.
void enlace_procurar(uint8_t canal);

// Passa a responder em unicast para este MAC.
esp_err_t enlace_registrar_celula(const uint8_t mac[MAC_TAMANHO]);

void enlace_enviar(const MsgCarrinho *msg);

#endif // ENLACE_H
