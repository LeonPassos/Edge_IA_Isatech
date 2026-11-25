#ifndef SEQUENCIA_H
#define SEQUENCIA_H

#include "../main.h"

#define SEQUENCIA_MAX_ETAPAS 48
#define SEQUENCIA_TEMPO_MAX_MS 60000

typedef struct {
  const Etapa *etapas;
  size_t total;
} Sequencia;

// Carrega o ciclo da NVS; se nao houver ou for invalido, usa o de fabrica.
// Chamar depois de posicoes_init().
esp_err_t sequencia_init(void);

// Ciclo completo (editavel). O ponteiro e fixo; o conteudo muda com set_sequence.
const Sequencia *sequencia_ciclo(void);

// Leva os dois bracos ao repouso (fixa).
const Sequencia *sequencia_retorno(void);

// Copia o ciclo atual para etapas (ate max) e informa o total de etapas.
esp_err_t get_sequence(Etapa *etapas, size_t max, size_t *total);

// Substitui o ciclo inteiro: valida todas as etapas, grava na NVS e apaga as
// poses criadas que ficaram sem uso. Chamar somente com a celula parada (a
// maquina de estados garante isso para os comandos MQTT). Retorna
// ESP_ERR_INVALID_ARG se alguma etapa for invalida (ver sequencia_erro()).
esp_err_t set_sequence(const Etapa *etapas, size_t total);

// Edicoes de uma etapa, montadas sobre set_sequence. Indices a partir de 0.
esp_err_t sequencia_inserir(size_t indice, const Etapa *etapa);  // indice == total: no fim
esp_err_t sequencia_remover(size_t indice);
esp_err_t sequencia_mover(size_t de, size_t para);
esp_err_t sequencia_restaurar(void);  // volta ao ciclo de fabrica

// Motivo da ultima recusa de set_sequence/edicao (texto estatico).
const char *sequencia_erro(void);

// true se alguma etapa do ciclo usa a pose no braco.
bool sequencia_usa_pose(uint8_t braco, const char *pose);

// Nomes das acoes no JSON ("mover", "garra", "ligar_esteira"...).
const char *sequencia_nome_acao(uint8_t acao);
bool sequencia_acao_por_nome(const char *nome, uint8_t *acao);

// Tempo usado quando o comando nao informa: o mesmo das etapas de fabrica.
uint32_t sequencia_tempo_padrao(uint8_t acao);

#endif // SEQUENCIA_H
