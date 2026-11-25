#include "celula/celula.h"
#include "bracos/bracos.h"
#include "esteira/esteira.h"
#include "eventos/eventos.h"
#include "saida/saida.h"
#include "sequencia/sequencia.h"

#define PRIORIDADE 4
#define NUCLEO     1

static const char *TAG = "celula";

// OCIOSO          -> parado, aceita iniciar, ciclo, cancelar (retorno) e manual
// MANUAL          -> movimento avulso por JSON em andamento
// AGUARDA_BRACO   -> etapa de braco enviada, esperando EVT_BRACO_CONCLUIDO
// AGUARDA_TEMPO   -> acomodacao ou esteira, esperando EVT_TEMPO_ESGOTADO
typedef enum { OCIOSO, MANUAL, AGUARDA_BRACO, AGUARDA_TEMPO } Estado;

// Estado abaixo: acessado somente pela tarefa da celula.
static Estado estado = OCIOSO;
static const Sequencia *seq = NULL;
static size_t proximaEtapa = 0;
static uint32_t tempoEtapa = 0;
static uint32_t idBraco = 0;
static bool modoLoop = false;            // repete o ciclo ao terminar
static bool cancelamentoPedido = false;  // termina o ciclo atual e para

// Lido pelo callback do esp_timer; escrito somente pela tarefa da celula.
static volatile uint32_t idTempo = 0;
static esp_timer_handle_t temporizador = NULL;

static void executarProxima(void);

static bool emSequencia(void) {
  return estado == AGUARDA_BRACO || estado == AGUARDA_TEMPO;
}

static bool emCiclo(void) {
  return emSequencia() && seq == &SEQ_CICLO;
}

static void aoEsgotarTempo(void *arg) {
  (void)arg;
  const Evento e = {.tipo = EVT_TEMPO_ESGOTADO, .id = idTempo};
  if (!eventos_enviar(&e, 10)) ESP_LOGE(TAG, "Fila de eventos cheia: fim de espera perdido.");
}

static void armarTempo(uint32_t ms) {
  esp_timer_stop(temporizador);  // ESP_ERR_INVALID_STATE se ja parado: esperado.
  ++idTempo;
  estado = AGUARDA_TEMPO;
  esp_timer_start_once(temporizador, (uint64_t)(ms > 0 ? ms : 1) * 1000);
}

static void irParaOcioso(void) {
  esp_timer_stop(temporizador);
  ++idTempo;  // Invalida um fim de espera que ja esteja na fila.
  estado = OCIOSO;
  seq = NULL;
  modoLoop = false;
  cancelamentoPedido = false;
}

static void abortar(const char *mensagem) {
  bracos_parar();
  esteira_desligar();
  irParaOcioso();
  saida_log(mensagem);
}

static void iniciarSequencia(const Sequencia *s) {
  seq = s;
  proximaEtapa = 0;
  executarProxima();
}

static void concluirSequencia(void) {
  esteira_desligar();
  if (seq == &SEQ_CICLO) {
    saida_carrinho("Finalizar");
    if (modoLoop && !cancelamentoPedido) {
      saida_log("Ciclo concluido. Iniciando o proximo (loop).");
      iniciarSequencia(&SEQ_CICLO);
      return;
    }
    saida_log(cancelamentoPedido ? "Cancelado: ciclo concluido, sistema em repouso."
                                 : "Ciclo concluido.");
  } else {
    saida_log("Bracos em repouso.");
  }
  irParaOcioso();
}

static bool etapaDeBracoInativo(const Etapa *e) {
  return (e->acao == MOVER || e->acao == GARRA) && e->braco >= bracos_ativos();
}

static void executarProxima(void) {
  while (proximaEtapa < seq->total && etapaDeBracoInativo(&seq->etapas[proximaEtapa])) ++proximaEtapa;
  if (proximaEtapa >= seq->total) {
    concluirSequencia();
    return;
  }

  const Etapa *e = &seq->etapas[proximaEtapa++];
  saida_log(e->mensagem);
  switch (e->acao) {
    case MOVER:
    case GARRA: {
      const bool aceito = e->acao == MOVER
          ? bracos_mover(e->braco, &e->pose, ++idBraco)
          : bracos_mover_eixo(e->braco, EIXO_GARRA, e->pose.garra, ++idBraco);
      if (!aceito) {
        abortar("Falha interna: fila dos bracos cheia. Ciclo abortado.");
        return;
      }
      tempoEtapa = e->tempo;
      estado = AGUARDA_BRACO;
      break;
    }
    case LIGAR_ESTEIRA:
      esteira_ligar();
      armarTempo(e->tempo);
      break;
    case DESLIGAR_ESTEIRA:
      esteira_desligar();
      // O cubo chegou ao fim da esteira: o carrinho pode iniciar a entrega.
      saida_carrinho("Iniciar");
      armarTempo(e->tempo);
      break;
  }
}

static void executarManual(const ComandoJson *c) {
  if (c->braco >= bracos_ativos()) {
    saida_log("Braco solicitado nao esta ativo.");
    return;
  }
  const uint8_t b = c->braco;
  uint8_t eixo = EIXO_GARRA;
  int angulo = 0;
  switch (c->acao) {
    case JSON_EIXO:         eixo = c->eixo; angulo = c->angulo; break;
    case JSON_ABRIR_GARRA:  angulo = b == 0 ? ABERTA_1 : ABERTA_2; break;
    case JSON_FECHAR_GARRA: angulo = b == 0 ? FECHADA_1 : FECHADA_2; break;
    case JSON_REPOUSO: {
      const Pose p = b == 0 ? (Pose){REPOUSO, ABERTA_1} : (Pose){REPOUSO_2, ABERTA_2};
      if (!bracos_angulo_valido(b, 0, p.base) || !bracos_angulo_valido(b, 1, p.ombro) ||
          !bracos_angulo_valido(b, 2, p.cotovelo) || !bracos_angulo_valido(b, 3, p.garra)) {
        saida_log("Angulo fora dos limites configurados para o servo.");
        return;
      }
      if (!bracos_mover(b, &p, ++idBraco)) {
        saida_log("Fila dos bracos cheia. Tente novamente.");
        return;
      }
      estado = MANUAL;
      saida_log("Comando JSON: movimento iniciado.");
      return;
    }
    default:
      return;
  }
  if (!bracos_angulo_valido(b, eixo, angulo)) {
    saida_log("Angulo fora dos limites configurados para o servo.");
    return;
  }
  if (!bracos_mover_eixo(b, eixo, angulo, ++idBraco)) {
    saida_log("Fila dos bracos cheia. Tente novamente.");
    return;
  }
  estado = MANUAL;
  saida_log("Comando JSON: movimento iniciado.");
}

static void tratarEvento(const Evento *e) {
  switch (e->tipo) {
    case EVT_ABORTAR:
      abortar("Abortado. Reposicione bracos e cubo antes de reiniciar.");
      break;

    case EVT_INICIAR_LOOP:
      if (estado == OCIOSO) {
        modoLoop = true;
        saida_log("Loop iniciado.");
        iniciarSequencia(&SEQ_CICLO);
      } else if (emCiclo()) {
        modoLoop = true;
        saida_log(cancelamentoPedido ? "Cancelamento desfeito: o loop continua."
                                     : "Loop ja em execucao.");
        cancelamentoPedido = false;
      } else {
        saida_log("Controle ocupado. Aguarde terminar ou envie parar.");
      }
      break;

    case EVT_CICLO_UNICO:
      if (estado == OCIOSO) {
        modoLoop = false;
        saida_log("Ciclo unico iniciado.");
        iniciarSequencia(&SEQ_CICLO);
      } else {
        saida_log("Controle ocupado. Aguarde terminar ou envie parar.");
      }
      break;

    case EVT_CANCELAR:
      if (emCiclo()) {
        cancelamentoPedido = true;
        modoLoop = false;
        saida_log("Cancelamento: o ciclo atual termina e o sistema para em repouso.");
      } else if (estado == OCIOSO) {
        saida_log("Retornando a posicao inicial.");
        iniciarSequencia(&SEQ_RETORNO);
      } else {
        saida_log("Aguarde o movimento atual terminar.");
      }
      break;

    case EVT_COMANDO_MANUAL:
      if (estado == OCIOSO) {
        executarManual(&e->manual);
      } else {
        saida_log("Controle ocupado. Aguarde terminar ou envie parar.");
      }
      break;

    case EVT_BRACO_CONCLUIDO:
      if (e->id != idBraco) break;  // Conclusao de um movimento ja abortado.
      if (estado == AGUARDA_BRACO) {
        armarTempo(tempoEtapa);  // Acomodacao contada depois do movimento.
      } else if (estado == MANUAL) {
        estado = OCIOSO;
        saida_log("Comando JSON: movimento concluido.");
      }
      break;

    case EVT_TEMPO_ESGOTADO:
      if (estado == AGUARDA_TEMPO && e->id == idTempo) executarProxima();
      break;
  }
}

static void task_celula(void *arg) {
  (void)arg;
  Evento e;
  for (;;) {
    if (eventos_receber(&e, portMAX_DELAY)) tratarEvento(&e);
  }
}

esp_err_t celula_init(void) {
  const esp_timer_create_args_t args = {
    .callback = aoEsgotarTempo,
    .name = "celula",
  };
  esp_err_t erro = esp_timer_create(&args, &temporizador);
  if (erro != ESP_OK) return erro;
  if (xTaskCreatePinnedToCore(task_celula, "Celula", 4096, NULL, PRIORIDADE, NULL, NUCLEO) != pdPASS) {
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}
