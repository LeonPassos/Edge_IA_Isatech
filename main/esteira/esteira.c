#include "esteira/esteira.h"

static bool ligada = false;

esp_err_t esteira_init(void) {
  // Nivel definido antes de habilitar a saida: o rele nao pulsa no boot.
  gpio_set_level(PIN_RELE, RELE_DESLIGADO);
  const gpio_config_t io = {
    .pin_bit_mask = 1ULL << PIN_RELE,
    .mode = GPIO_MODE_OUTPUT,
    .pull_up_en = GPIO_PULLUP_ENABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
  };
  const esp_err_t erro = gpio_config(&io);
  esteira_desligar();
  return erro;
}

void esteira_ligar(void) {
  gpio_set_level(PIN_RELE, RELE_LIGADO);
  ligada = true;
}

void esteira_desligar(void) {
  gpio_set_level(PIN_RELE, RELE_DESLIGADO);
  ligada = false;
}

bool esteira_ligada(void) {
  return ligada;
}
