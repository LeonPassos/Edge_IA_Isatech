#ifndef SAIDA_H
#define SAIDA_H

#include "../main.h"

// Fila de saida: log no monitor serial e publicacoes MQTT ficam numa tarefa
// de baixa prioridade, para que nenhuma tarefa de controle bloqueie em rede.
// Os textos devem ser estaticos: a fila guarda apenas o ponteiro.
esp_err_t saida_init(void);

void saida_log(const char *texto);

// Comando ao carrinho atual (MQTT, QoS 1): "Iniciar" ou "Finalizar".
void saida_carrinho(const char *comando);

#endif // SAIDA_H
