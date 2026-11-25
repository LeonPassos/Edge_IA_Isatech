#include "saida/saida.h"
#include <stdarg.h>

#define TAMANHO_FILA 24
#define PRIORIDADE   1

typedef struct {
  const char *topico;
  uint8_t qos;
  char texto[SAIDA_TEXTO_MAX];
} Mensagem;

static const char *TAG = "saida";
static QueueHandle_t fila = NULL;

// Fila cheia apos espera_ms: a mensagem e descartada para nao atrasar quem chamou.
static void enfileirar(const char *topico, const char *texto, uint8_t qos, uint32_t espera_ms) {
  if (fila == NULL) return;
  Mensagem m = {.topico = topico, .qos = qos};
  strlcpy(m.texto, texto, sizeof(m.texto));
  xQueueSend(fila, &m, pdMS_TO_TICKS(espera_ms));
}

void saida_log(const char *texto) {
  enfileirar(TOPICO_LOG, texto, 0, 0);
}

static void logv(uint32_t espera_ms, const char *formato, va_list args) {
  char texto[SAIDA_TEXTO_MAX];
  vsnprintf(texto, sizeof(texto), formato, args);
  enfileirar(TOPICO_LOG, texto, 0, espera_ms);
}

void saida_logf(const char *formato, ...) {
  va_list args;
  va_start(args, formato);
  logv(0, formato, args);
  va_end(args);
}

void saida_logf_aguardando(uint32_t espera_ms, const char *formato, ...) {
  va_list args;
  va_start(args, formato);
  logv(espera_ms, formato, args);
  va_end(args);
}

void saida_carrinho(const char *comando) {
  enfileirar(TOPICO_CARRINHO, comando, 1, 0);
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
