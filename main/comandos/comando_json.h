#ifndef COMANDO_JSON_H
#define COMANDO_JSON_H

#include "../main.h"

typedef enum {
  JSON_INICIAR,       // inicia o loop
  JSON_CICLO,         // um ciclo e para
  JSON_CANCELAR,      // termina o ciclo atual e para (cancelamento suave)
  JSON_PARAR,         // para tudo imediatamente
  JSON_EIXO,
  JSON_ABRIR_GARRA,
  JSON_FECHAR_GARRA,
  JSON_REPOUSO,
  JSON_SET_POSITION,  // troca os angulos de uma pose existente
  JSON_GET_POSITION,  // angulos do braco neste instante
  JSON_GET_SEQUENCE,  // lista o ciclo com os angulos
  JSON_SET_SEQUENCE,  // edita o ciclo (op)
  JSON_CARRINHO_P1,   // leva o carrinho ao fim de curso P1
  JSON_CARRINHO_P2,   // leva o carrinho ao fim de curso P2
  JSON_CARRINHO_PARAR,
  JSON_GET_CARRINHO,  // conexao, estado e fins de curso
} ComandoAcao;

typedef enum {
  OP_INSERIR,
  OP_REMOVER,
  OP_MOVER,
  OP_RESTAURAR,
} OperacaoSequencia;

typedef struct {
  ComandoAcao acao;
  uint8_t braco;      // Indice: 0 ou 1.
  uint8_t eixo;       // mexer_*: base, ombro, cotovelo, garra (0..3).
  int angulo;         // mexer_*; set_position de pose de garra
  int angulos[3];     // set_position de pose de local; pose nova em inserir
  bool temAngulo;
  bool temAngulos;
  bool atual;         // set_position: usar os angulos do momento
  NomePose pose;      // set_position
  OperacaoSequencia op;
  uint16_t indice;    // inserir, remover
  uint16_t de, para;  // mover
  Etapa etapa;        // inserir
} ComandoJson;
#define COMANDO_JSON_MAX 256


// Parser independente dos atuadores. Valida formato e tipos; a existencia das
// poses e os limites dos servos sao conferidos por quem executa.
// Nao altera saida em caso de erro. Exemplos em docs/comandos-json.md.
bool comandoJsonParse(const char *dados, size_t tamanho, ComandoJson *saida);

#endif // COMANDO_JSON_H
