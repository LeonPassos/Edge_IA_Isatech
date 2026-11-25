#ifndef BRACOS_H
#define BRACOS_H

#include "../main.h"

#define EIXO_GARRA 3

// Valida a configuracao, conecta os servos nos angulos iniciais e cria a
// tarefa que interpola os movimentos. Somente essa tarefa escreve nos servos.
esp_err_t bracos_init(void);

uint8_t bracos_ativos(void);

// true se o angulo esta dentro dos limites configurados do eixo.
bool bracos_angulo_valido(uint8_t braco, uint8_t eixo, int angulo);

// Pedidos assincronos. Ao terminar, a tarefa envia EVT_BRACO_CONCLUIDO com o
// mesmo id. Um pedido novo substitui o movimento em andamento. Angulos fora
// dos limites sao limitados. Retornam false se a fila de pedidos estiver cheia.
bool bracos_mover(uint8_t braco, const Pose *pose, uint32_t id);
bool bracos_mover_eixo(uint8_t braco, uint8_t eixo, int angulo, uint32_t id);

// Interrompe o movimento na posicao atual, sem evento de conclusao.
void bracos_parar(void);

// Angulos do braco neste instante (base, ombro, cotovelo, garra). Durante um
// movimento, o valor da ultima atualizacao (a cada 20 ms). E o angulo
// comandado: os servos nao informam a posicao real. Pode ser chamada de
// qualquer tarefa. ESP_ERR_INVALID_ARG se o braco nao esta ativo.
esp_err_t get_position(uint8_t braco, Pose *angulos);

#endif // BRACOS_H
