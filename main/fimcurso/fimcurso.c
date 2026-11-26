#include "fimcurso/fimcurso.h"

esp_err_t fimcurso_init(void) {
  const gpio_config_t io = {
    .pin_bit_mask = (1ULL << PIN_FIM_CURSO_P1) | (1ULL << PIN_FIM_CURSO_P2),
    .mode = GPIO_MODE_INPUT,
    .pull_up_en = GPIO_PULLUP_ENABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
  };
  return gpio_config(&io);
}

void fimcurso_ler(bool *p1, bool *p2) {
  *p1 = gpio_get_level(PIN_FIM_CURSO_P1) == FIM_CURSO_NIVEL_ACIONADO;
  *p2 = gpio_get_level(PIN_FIM_CURSO_P2) == FIM_CURSO_NIVEL_ACIONADO;
}
