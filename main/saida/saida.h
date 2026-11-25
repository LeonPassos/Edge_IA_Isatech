#ifndef SAIDA_H
#define SAIDA_H

#include "../main.h"

// Fila de saida: log no monitor serial e publicacoes MQTT ficam numa tarefa
// de baixa prioridade, para que nenhuma tarefa de controle bloqueie em rede.
// O texto e copiado para a fila (ate SAIDA_TEXTO_MAX - 1 caracteres).
#define SAIDA_TEXTO_MAX 200

esp_err_t saida_init(void);

void saida_log(const char *texto);

// Como printf; o texto e cortado em SAIDA_TEXTO_MAX - 1 caracteres.
void saida_logf(const char *formato, ...) __attribute__((format(printf, 1, 2)));

// Como saida_logf, mas espera ate espera_ms por vaga na fila. Para respostas
// com muitas linhas (ex.: get_sequence), que estourariam a fila.
void saida_logf_aguardando(uint32_t espera_ms, const char *formato, ...) __attribute__((format(printf, 2, 3)));

// Comando ao carrinho atual (MQTT, QoS 1): "Iniciar" ou "Finalizar".
void saida_carrinho(const char *comando);

#endif // SAIDA_H
