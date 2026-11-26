#ifndef MOTOR_H
#define MOTOR_H

#include <esp_err.h>
#include <stdint.h>
#include "protocolo_carrinho.h"

// Motores do carrinho na ponte H (PWM por LEDC). Os dois motores, se houver,
// andam juntos no mesmo sentido.
esp_err_t motor_init(void);

// percentual de 0 a 100.
void motor_acionar(SentidoCarrinho sentido, uint8_t percentual);

void motor_parar(void);

#endif // MOTOR_H
