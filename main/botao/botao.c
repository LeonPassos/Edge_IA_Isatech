#include "botao/botao.h"
#include "eventos/eventos.h"
#include "saida/saida.h"

#define PRIORIDADE 3
#define NUCLEO     1

static const char *TAG = "botao";

typedef enum {
  LIVRE,            // aguardando o primeiro toque
  PRESSIONADO,      // primeiro toque em andamento
  AGUARDA_SEGUNDO,  // soltou: janela para o segundo toque
  AGUARDA_SOLTAR,   // gesto ja reconhecido; ignora ate soltar
} Fase;

static uint32_t tempoAtualMs(void) {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

static void emitir(TipoEvento tipo, const char *mensagem) {
  const Evento e = {.tipo = tipo};
  const bool enviado = tipo == EVT_ABORTAR ? eventos_enviar_urgente(&e) : eventos_enviar(&e, 0);
  if (!enviado) ESP_LOGE(TAG, "Fila de eventos cheia: gesto descartado.");
  saida_log(mensagem);
}

// Leitura periodica: o debounce e a contagem de toques ficam numa so maquina,
// sem interrupcao. O botao 1 toque so e confirmado apos BOTAO_DUPLO_MS.
static void task_botao(void *arg) {
  (void)arg;
  Fase fase = LIVRE;
  bool estavel = false, brutoAnterior = false;
  uint32_t mudouEm = tempoAtualMs(), marco = 0;
  TickType_t ultimo = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&ultimo, pdMS_TO_TICKS(BOTAO_PERIODO_MS));
    const uint32_t agora = tempoAtualMs();
    const bool bruto = gpio_get_level(PIN_BOTAO) == 0;  // pressionado = nivel baixo
    if (bruto != brutoAnterior) {
      brutoAnterior = bruto;
      mudouEm = agora;
    }
    const bool antes = estavel;
    if (agora - mudouEm >= BOTAO_DEBOUNCE_MS) estavel = bruto;
    const bool apertou = estavel && !antes;
    const bool soltou = !estavel && antes;

    switch (fase) {
      case LIVRE:
        if (apertou) {
          fase = PRESSIONADO;
          marco = agora;
        }
        break;
      case PRESSIONADO:
        if (soltou) {
          fase = AGUARDA_SEGUNDO;
          marco = agora;
        } else if (agora - marco >= BOTAO_LONGO_MS) {
          emitir(EVT_ABORTAR, "Botao: toque longo (abortar).");
          fase = AGUARDA_SOLTAR;
        }
        break;
      case AGUARDA_SEGUNDO:
        if (apertou) {
          emitir(EVT_CANCELAR, "Botao: 2 toques (cancelar).");
          fase = AGUARDA_SOLTAR;
        } else if (agora - marco >= BOTAO_DUPLO_MS) {
          emitir(EVT_INICIAR_LOOP, "Botao: 1 toque (iniciar loop).");
          fase = LIVRE;
        }
        break;
      case AGUARDA_SOLTAR:
        if (soltou) fase = LIVRE;
        break;
    }
  }
}

esp_err_t botao_init(void) {
  const gpio_config_t io = {
    .pin_bit_mask = 1ULL << PIN_BOTAO,
    .mode = GPIO_MODE_INPUT,
    .pull_up_en = GPIO_PULLUP_ENABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
  };
  const esp_err_t erro = gpio_config(&io);
  if (erro != ESP_OK) return erro;
  if (xTaskCreatePinnedToCore(task_botao, "Botao", 3072, NULL, PRIORIDADE, NULL, NUCLEO) != pdPASS) {
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}
