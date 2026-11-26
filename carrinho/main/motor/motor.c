#include "motor/motor.h"
#include "Defines.h"
#include <driver/ledc.h>

#define MODO      LEDC_LOW_SPEED_MODE
#define TIMER     LEDC_TIMER_0
#define RESOLUCAO LEDC_TIMER_10_BIT
#define DUTY_MAX  ((1u << 10) - 1)

// Canal LEDC de cada entrada da ponte H: IA, IB de A e de B.
static const gpio_num_t PINOS[] = {
  PIN_MOTOR_A_IA, PIN_MOTOR_A_IB, PIN_MOTOR_B_IA, PIN_MOTOR_B_IB,
};
#define TOTAL_PINOS (sizeof(PINOS) / sizeof(PINOS[0]))

static void definir(size_t i, uint32_t duty) {
  if (PINOS[i] == GPIO_NUM_NC) return;
  ledc_set_duty(MODO, (ledc_channel_t)i, duty);
  ledc_update_duty(MODO, (ledc_channel_t)i);
}

esp_err_t motor_init(void) {
  const ledc_timer_config_t timer = {
    .speed_mode = MODO,
    .duty_resolution = RESOLUCAO,
    .timer_num = TIMER,
    .freq_hz = MOTOR_PWM_HZ,
    .clk_cfg = LEDC_AUTO_CLK,
  };
  esp_err_t erro = ledc_timer_config(&timer);
  if (erro != ESP_OK) return erro;
  for (size_t i = 0; i < TOTAL_PINOS; ++i) {
    if (PINOS[i] == GPIO_NUM_NC) continue;
    const ledc_channel_config_t canal = {
      .gpio_num = PINOS[i],
      .speed_mode = MODO,
      .channel = (ledc_channel_t)i,
      .timer_sel = TIMER,
      .duty = 0,  // motor parado desde a configuracao
      .hpoint = 0,
    };
    erro = ledc_channel_config(&canal);
    if (erro != ESP_OK) return erro;
  }
  return ESP_OK;
}

void motor_acionar(SentidoCarrinho sentido, uint8_t percentual) {
  if (percentual > 100) percentual = 100;
  const uint32_t duty = DUTY_MAX * percentual / 100;
  const bool paraP2 = (sentido == SENTIDO_P2) != (MOTOR_INVERTIDO != 0);
  // Zera a entrada oposta antes de acionar: nunca as duas em PWM.
  definir(paraP2 ? 1 : 0, 0);
  definir(paraP2 ? 3 : 2, 0);
  definir(paraP2 ? 0 : 1, duty);
  definir(paraP2 ? 2 : 3, duty);
}

void motor_parar(void) {
  for (size_t i = 0; i < TOTAL_PINOS; ++i) definir(i, 0);
}
