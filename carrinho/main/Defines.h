#ifndef DEFINES_H
#define DEFINES_H

#include <driver/gpio.h>

// Ponte H dupla L9110S / HG7881. Cada motor tem duas entradas:
//   IA = PWM, IB = 0 -> um sentido;  IA = 0, IB = PWM -> outro;  0/0 -> parado.
// Pinos provisorios: troque pelos da sua montagem. Evite 0, 2, 12, 15
// (strapping) e 6..11 (flash). GPIO 14 pulsa no boot.
#define PIN_MOTOR_A_IA GPIO_NUM_25
#define PIN_MOTOR_A_IB GPIO_NUM_26
// Segundo motor (canal B do modulo). Com um so motor: GPIO_NUM_NC nos dois.
#define PIN_MOTOR_B_IA GPIO_NUM_27
#define PIN_MOTOR_B_IB GPIO_NUM_33

// 1 se o carrinho andar para P1 quando mandado para P2.
#define MOTOR_INVERTIDO 0

#define MOTOR_PWM_HZ          1000
#define MOTOR_VELOCIDADE_PCT  60   // em regime; menor = menos ultrapassagem no fim de curso
#define MOTOR_PARTIDA_PCT     35   // abaixo disso o motor nao vence o atrito
#define MOTOR_RAMPA_MS        300  // de PARTIDA a VELOCIDADE; a parada e imediata

#endif // DEFINES_H
