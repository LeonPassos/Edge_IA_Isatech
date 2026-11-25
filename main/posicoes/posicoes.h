#ifndef POSICOES_H
#define POSICOES_H

#include "../main.h"

// Biblioteca de poses de cada braco, gravada na NVS.
//   Pose de local (repouso, acima_cubo...): base, ombro e cotovelo.
//   Pose de garra (garra_aberta, garra_fechada): somente a garra.
// As poses de fabrica sempre existem; poses novas sao criadas pela edicao da
// sequencia (set_sequence) e apagadas quando nenhuma etapa as usa mais.

#define POSES_MAX_POR_BRACO 16

// Valor nos eixos que a pose nao usa.
#define ANGULO_NAO_USADO (-1)

// Carrega as poses da NVS. Chamar depois de nvs_flash_init() (feito em
// wifi_init_sta) e antes de bracos_init() e sequencia_init().
esp_err_t posicoes_init(void);

// Troca os angulos de uma pose existente e grava na NVS. Pose de local usa
// base, ombro e cotovelo; pose de garra usa garra; os demais campos sao
// ignorados. Retorna:
//   ESP_ERR_NOT_FOUND    a pose nao existe no braco
//   ESP_ERR_INVALID_ARG  braco invalido ou angulo fora dos limites do servo
//   erro da NVS          a pose anterior continua valendo
esp_err_t set_position(uint8_t braco, const char *pose, const Pose *angulos);

// Angulos gravados da pose (eixos nao usados = ANGULO_NAO_USADO).
// ESP_ERR_NOT_FOUND se a pose nao existe no braco.
esp_err_t posicoes_ler(uint8_t braco, const char *pose, Pose *angulos);

bool posicoes_existe(uint8_t braco, const char *pose);

// true se a pose existe e guarda somente a garra.
bool posicoes_eh_garra(uint8_t braco, const char *pose);

// Cria uma pose de local (base, ombro, cotovelo). Retorna ESP_ERR_INVALID_STATE
// se ja existe, ESP_ERR_NO_MEM se o braco ja tem POSES_MAX_POR_BRACO poses e
// ESP_ERR_INVALID_ARG para nome ou angulos invalidos.
esp_err_t posicoes_criar(uint8_t braco, const char *pose, const Pose *angulos);

// Apaga as poses criadas (nunca as de fabrica) para as quais usada() retorna false.
esp_err_t posicoes_remover_nao_usadas(bool (*usada)(uint8_t braco, const char *pose));

// 1 a NOME_POSE_MAX caracteres: letras minusculas, digitos e '_'.
bool posicoes_nome_valido(const char *nome);

#endif // POSICOES_H
