#include "saida/saida.h"

#define TAMANHO_FILA 24
#define PRIORIDADE   1

typedef struct {
  const char *topico;
  const char *texto;
  uint8_t qos;
} Mensagem;

static const char *TAG = "saida";
static QueueHandle_t fila = NULL;

static void enfileirar(const char *topico, const char *texto, uint8_t qos) {
  const Mensagem m = {.topico = topico, .texto = texto, .qos = qos};
  // Fila cheia: a mensagem e descartada para nao atrasar quem chamou.
  if (fila != NULL) xQueueSend(fila, &m, 0);
}

void saida_log(const char *texto) {
  enfileirar(TOPICO_LOG, texto, 0);
}

void saida_carrinho(const char *comando) {
  enfileirar(TOPICO_CARRINHO, comando, 1);
}

static void task_saida(void *arg) {
  (void)arg;
  Mensagem m;
  for (;;) {
    if (xQueueReceive(fila, &m, portMAX_DELAY) != pdTRUE) continue;
    ESP_LOGI(TAG, "[%s] %s", m.topico, m.texto);
    const esp_err_t erro = mqtt_publish(m.topico, m.texto, m.qos, false);
    if (erro != ESP_OK && m.qos > 0) {
      ESP_LOGE(TAG, "Falha ao publicar \"%s\" em %s: %s", m.texto, m.topico, esp_err_to_name(erro));
    }
  }
}

esp_err_t saida_init(void) {
  if (fila != NULL) return ESP_ERR_INVALID_STATE;
  fila = xQueueCreate(TAMANHO_FILA, sizeof(Mensagem));
  if (fila == NULL) return ESP_ERR_NO_MEM;
  if (xTaskCreate(task_saida, "Saida", 4096, NULL, PRIORIDADE, NULL) != pdPASS) {
    vQueueDelete(fila);
    fila = NULL;
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}
