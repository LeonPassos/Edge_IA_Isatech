#ifndef EVENTOS_H
#define EVENTOS_H

#include "../main.h"

// Tudo que a FSM da celula precisa saber chega como evento nesta fila.
typedef enum {
  EVT_INICIAR_LOOP,     // 1 toque ou MQTT "iniciar": ciclos ate cancelar
  EVT_CICLO_UNICO,      // MQTT "ciclo": um ciclo e para
  EVT_CANCELAR,         // 2 toques ou MQTT "cancelar": termina o ciclo e para
  EVT_ABORTAR,          // toque longo ou MQTT "parar": para tudo imediatamente
  EVT_COMANDO_MANUAL,   // movimento avulso por JSON (campo manual)
  EVT_BRACO_CONCLUIDO,  // movimento de braco terminou (campo id)
  EVT_TEMPO_ESGOTADO,   // espera da etapa terminou (campo id)
} TipoEvento;

typedef struct {
  TipoEvento tipo;
  uint32_t id;          // Correlaciona pedido e conclusao; descarta eventos antigos.
  ComandoJson manual;
} Evento;

esp_err_t eventos_init(void);

// Nao chamar de ISR. espera em ms; 0 = nao bloqueia.
bool eventos_enviar(const Evento *e, uint32_t espera_ms);

// Vai para o inicio da fila: abortar passa na frente dos demais eventos.
bool eventos_enviar_urgente(const Evento *e);

bool eventos_receber(Evento *e, TickType_t espera);

#endif // EVENTOS_H
