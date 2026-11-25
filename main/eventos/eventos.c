#include "eventos/eventos.h"

#define TAMANHO_FILA 16

static QueueHandle_t fila = NULL;

esp_err_t eventos_init(void) {
  if (fila != NULL) return ESP_ERR_INVALID_STATE;
  fila = xQueueCreate(TAMANHO_FILA, sizeof(Evento));
  return fila != NULL ? ESP_OK : ESP_ERR_NO_MEM;
}

bool eventos_enviar(const Evento *e, uint32_t espera_ms) {
  return fila != NULL && xQueueSend(fila, e, pdMS_TO_TICKS(espera_ms)) == pdTRUE;
}

bool eventos_enviar_urgente(const Evento *e) {
  return fila != NULL && xQueueSendToFront(fila, e, 0) == pdTRUE;
}

bool eventos_receber(Evento *e, TickType_t espera) {
  return fila != NULL && xQueueReceive(fila, e, espera) == pdTRUE;
}
