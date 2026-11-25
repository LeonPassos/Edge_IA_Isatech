#ifndef TIPOS_H
#define TIPOS_H

#include <stdint.h>

// Coordenadas em graus. Servo posicional; nao usar servo de rotacao continua.
typedef struct {
  int base;
  int ombro;
  int cotovelo;
  int garra;
} Pose;

// Poses sao identificadas pelo nome (letras minusculas, digitos e '_').
#define NOME_POSE_MAX 20
typedef char NomePose[NOME_POSE_MAX + 1];

// Nomes das poses de garra, existentes em todos os bracos.
#define POSE_GARRA_ABERTA  "garra_aberta"
#define POSE_GARRA_FECHADA "garra_fechada"
#define POSE_REPOUSO       "repouso"

typedef enum {
  MOVER,             // vai ate pose, com a garra em garra
  GARRA,             // so a garra vai ate garra
  LIGAR_ESTEIRA,     // liga e espera tempo
  DESLIGAR_ESTEIRA,  // desliga, avisa o carrinho e espera tempo
  ESPERAR,           // so espera tempo
  ACAO_TOTAL
} Acao;

// Uma etapa da sequencia. Tamanho fixo: e gravada assim na NVS.
typedef struct {
  uint8_t acao;      // Acao
  uint8_t braco;     // MOVER e GARRA
  NomePose pose;     // MOVER: pose de local (base, ombro, cotovelo)
  NomePose garra;    // MOVER e GARRA: pose de garra
  uint32_t tempo;    // ms: acomodacao apos o movimento, ou duracao da espera
} Etapa;

#endif // TIPOS_H
