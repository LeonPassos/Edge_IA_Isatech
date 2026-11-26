#include "celula/celula.h"
#include "bracos/bracos.h"
#include "carrinho/carrinho.h"
#include "esteira/esteira.h"
#include "eventos/eventos.h"
#include "posicoes/posicoes.h"
#include "saida/saida.h"
#include "sequencia/sequencia.h"

#define PRIORIDADE 4
#define NUCLEO     1

// Espera por vaga na fila de saida em respostas com muitas linhas.
#define ESPERA_RESPOSTA_MS 100

static const char *TAG = "celula";

// OCIOSO          -> parado, aceita iniciar, ciclo, cancelar (retorno) e manual
// MANUAL          -> movimento avulso por JSON em andamento
// AGUARDA_BRACO   -> etapa de braco enviada, esperando EVT_BRACO_CONCLUIDO
// AGUARDA_TEMPO   -> acomodacao, esteira ou espera, esperando EVT_TEMPO_ESGOTADO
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
  return emSequencia() && seq == sequencia_ciclo();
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
  carrinho_parar();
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
  if (seq == sequencia_ciclo()) {
    saida_carrinho("Finalizar");
    if (modoLoop && !cancelamentoPedido) {
      saida_log("Ciclo concluido. Iniciando o proximo (loop).");
      iniciarSequencia(sequencia_ciclo());
      return;
    }
    saida_log(cancelamentoPedido ? "Cancelado: ciclo concluido, sistema em repouso."
                                 : "Ciclo concluido.");
  } else {
    saida_log("Bracos em repouso.");
  }
  irParaOcioso();
}

static bool etapaDeBraco(const Etapa *e) {
  return e->acao == MOVER || e->acao == GARRA;
}

static void registrarEtapa(size_t n, size_t total, const Etapa *e) {
  const unsigned i = (unsigned)n, t = (unsigned)total;
  const unsigned long ms = (unsigned long)e->tempo;
  switch (e->acao) {
    case MOVER:
      saida_logf("Etapa %u/%u: braco %u -> %s (%s).", i, t, e->braco, e->pose, e->garra);
      break;
    case GARRA:
      saida_logf("Etapa %u/%u: braco %u, garra -> %s.", i, t, e->braco, e->garra);
      break;
    case LIGAR_ESTEIRA:
      saida_logf("Etapa %u/%u: esteira ligada por %lu ms.", i, t, ms);
      break;
    case DESLIGAR_ESTEIRA:
      saida_logf("Etapa %u/%u: esteira desligada; acomodacao de %lu ms.", i, t, ms);
      break;
    default:
      saida_logf("Etapa %u/%u: esperar %lu ms.", i, t, ms);
      break;
  }
}

static void executarProxima(void) {
  while (proximaEtapa < seq->total && etapaDeBraco(&seq->etapas[proximaEtapa]) &&
         seq->etapas[proximaEtapa].braco >= bracos_ativos()) ++proximaEtapa;
  if (proximaEtapa >= seq->total) {
    concluirSequencia();
    return;
  }

  const Etapa *e = &seq->etapas[proximaEtapa++];
  registrarEtapa(proximaEtapa, seq->total, e);
  switch (e->acao) {
    case MOVER:
    case GARRA: {
      // Angulos lidos agora: uma pose alterada vale a partir da proxima etapa.
      Pose local = {0}, garra = {0};
      if (posicoes_ler(e->braco, e->garra, &garra) != ESP_OK ||
          (e->acao == MOVER && posicoes_ler(e->braco, e->pose, &local) != ESP_OK)) {
        abortar("Falha interna: pose da etapa nao existe no braco. Ciclo abortado.");
        return;
      }
      const Pose alvo = {local.base, local.ombro, local.cotovelo, garra.garra};
      const bool aceito = e->acao == MOVER
          ? bracos_mover(e->braco, &alvo, ++idBraco)
          : bracos_mover_eixo(e->braco, EIXO_GARRA, garra.garra, ++idBraco);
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
    default:
      armarTempo(e->tempo);
      break;
  }
}

// ---------------------------------------------------------------- comandos

static bool bracoAtivo(uint8_t b) {
  if (b < bracos_ativos()) return true;
  saida_log("Braco solicitado nao esta ativo.");
  return false;
}

static void iniciarManual(bool aceito) {
  if (!aceito) {
    saida_log("Fila dos bracos cheia. Tente novamente.");
    return;
  }
  estado = MANUAL;
  saida_log("Comando JSON: movimento iniciado.");
}

// Respondido em qualquer estado: so le.
static void executarGetPosition(const ComandoJson *c) {
  if (!bracoAtivo(c->braco)) return;
  Pose a;
  get_position(c->braco, &a);
  saida_logf("{\"braco\":%u,\"base\":%d,\"ombro\":%d,\"cotovelo\":%d,\"garra\":%d}",
             c->braco, a.base, a.ombro, a.cotovelo, a.garra);
}

// Uma linha JSON por etapa, com os angulos atuais de cada pose.
static void executarGetSequence(void) {
  static Etapa etapas[SEQUENCIA_MAX_ETAPAS];
  size_t total = 0;
  get_sequence(etapas, SEQUENCIA_MAX_ETAPAS, &total);
  saida_logf_aguardando(ESPERA_RESPOSTA_MS, "{\"etapas\":%u}", (unsigned)total);
  for (size_t i = 0; i < total; ++i) {
    const Etapa *e = &etapas[i];
    const unsigned long ms = (unsigned long)e->tempo;
    const char *acao = sequencia_nome_acao(e->acao);
    Pose l = {0}, g = {0};
    if (etapaDeBraco(e)) posicoes_ler(e->braco, e->garra, &g);
    if (e->acao == MOVER) {
      posicoes_ler(e->braco, e->pose, &l);
      saida_logf_aguardando(ESPERA_RESPOSTA_MS,
          "{\"i\":%u,\"acao\":\"%s\",\"braco\":%u,\"pose\":\"%s\",\"angulos\":[%d,%d,%d],"
          "\"garra\":\"%s\",\"angulo_garra\":%d,\"tempo\":%lu}",
          (unsigned)i, acao, e->braco, e->pose, l.base, l.ombro, l.cotovelo, e->garra, g.garra, ms);
    } else if (e->acao == GARRA) {
      saida_logf_aguardando(ESPERA_RESPOSTA_MS,
          "{\"i\":%u,\"acao\":\"%s\",\"braco\":%u,\"garra\":\"%s\",\"angulo_garra\":%d,\"tempo\":%lu}",
          (unsigned)i, acao, e->braco, e->garra, g.garra, ms);
    } else {
      saida_logf_aguardando(ESPERA_RESPOSTA_MS, "{\"i\":%u,\"acao\":\"%s\",\"tempo\":%lu}",
                            (unsigned)i, acao, ms);
    }
  }
}

static void executarGetCarrinho(void) {
  SituacaoCarrinho c;
  carrinho_situacao(&c);
  saida_logf("{\"conectado\":%s,\"estado\":\"%s\",\"ultima_parada\":\"%s\",\"p1\":%s,\"p2\":%s,"
             "\"falha_fim_curso\":%s}",
             c.conectado ? "true" : "false",
             c.conectado ? carrinho_nome_estado(c.estadoRemoto) : "desconectado",
             carrinho_nome_motivo(c.motivoRemoto),
             c.p1 ? "true" : "false", c.p2 ? "true" : "false",
             c.falhaFimCurso ? "true" : "false");
}

static void executarSetPosition(const ComandoJson *c) {
  if (!bracoAtivo(c->braco)) return;
  if (!posicoes_existe(c->braco, c->pose)) {
    saida_logf("Pose nao salva: \"%s\" nao existe no braco %u.", c->pose, c->braco);
    return;
  }
  const bool garra = posicoes_eh_garra(c->braco, c->pose);
  Pose a;
  if (c->atual) {
    get_position(c->braco, &a);
  } else if (garra && c->temAngulo) {
    a = (Pose){0, 0, 0, c->angulo};
  } else if (!garra && c->temAngulos) {
    a = (Pose){c->angulos[0], c->angulos[1], c->angulos[2], 0};
  } else {
    saida_logf("Pose nao salva: %s recebe %s.", c->pose,
               garra ? "\"angulo\" (pose de garra)" : "\"angulos\" [base, ombro, cotovelo]");
    return;
  }
  const esp_err_t erro = set_position(c->braco, c->pose, &a);
  if (erro == ESP_OK) {
    Pose s;
    posicoes_ler(c->braco, c->pose, &s);
    if (garra) {
      saida_logf("Pose salva: braco %u, %s, garra %d.", c->braco, c->pose, s.garra);
    } else {
      saida_logf("Pose salva: braco %u, %s, [%d,%d,%d].", c->braco, c->pose, s.base, s.ombro, s.cotovelo);
    }
  } else if (erro == ESP_ERR_INVALID_ARG) {
    saida_log("Pose nao salva: angulo fora dos limites configurados para o servo.");
  } else {
    saida_logf("Pose nao salva: erro na NVS (%s).", esp_err_to_name(erro));
  }
}

static void inserirEtapa(const ComandoJson *c) {
  const Etapa *e = &c->etapa;
  bool criada = false;
  if (c->temAngulos) {
    // Etapa com angulos: cria a pose nova antes de inserir.
    if (e->braco >= bracos_ativos()) {
      saida_log("Etapa nao inserida: braco nao esta ativo.");
      return;
    }
    if (posicoes_existe(e->braco, e->pose)) {
      saida_logf("Etapa nao inserida: a pose \"%s\" ja existe. Envie sem \"angulos\" para usa-la, "
                 "ou ajuste-a com set_position.", e->pose);
      return;
    }
    const Pose nova = {c->angulos[0], c->angulos[1], c->angulos[2], 0};
    const esp_err_t erro = posicoes_criar(e->braco, e->pose, &nova);
    if (erro == ESP_ERR_NO_MEM) {
      saida_logf("Etapa nao inserida: o braco ja tem %d poses.", POSES_MAX_POR_BRACO);
      return;
    }
    if (erro != ESP_OK) {
      saida_log("Etapa nao inserida: angulos fora dos limites ou erro na NVS.");
      return;
    }
    criada = true;
  }
  if (sequencia_inserir(c->indice, e) == ESP_OK) {
    saida_logf("Etapa inserida na posicao %u%s.", c->indice, criada ? " (pose nova criada)" : "");
  } else {
    saida_logf("Etapa nao inserida: %s.", sequencia_erro());
    // A pose criada nao ficou em uso: apaga.
    if (criada) posicoes_remover_nao_usadas(sequencia_usa_pose);
  }
}

static void executarSetSequence(const ComandoJson *c) {
  esp_err_t erro = ESP_OK;
  switch (c->op) {
    case OP_INSERIR:
      inserirEtapa(c);
      return;
    case OP_REMOVER:
      erro = sequencia_remover(c->indice);
      if (erro == ESP_OK) saida_logf("Etapa %u removida.", c->indice);
      break;
    case OP_MOVER:
      erro = sequencia_mover(c->de, c->para);
      if (erro == ESP_OK) saida_logf("Etapa movida de %u para %u.", c->de, c->para);
      break;
    case OP_RESTAURAR:
      erro = sequencia_restaurar();
      if (erro == ESP_OK) saida_log("Sequencia de fabrica restaurada.");
      break;
  }
  if (erro != ESP_OK) saida_logf("Sequencia nao alterada: %s.", sequencia_erro());
}

static void executarManual(const ComandoJson *c) {
  switch (c->acao) {
    case JSON_SET_POSITION:
      executarSetPosition(c);
      return;
    case JSON_SET_SEQUENCE:
      executarSetSequence(c);
      return;
    case JSON_CARRINHO_P1:
      carrinho_ir(SENTIDO_P1);
      return;
    case JSON_CARRINHO_P2:
      carrinho_ir(SENTIDO_P2);
      return;
    default:
      break;
  }
  if (!bracoAtivo(c->braco)) return;
  const uint8_t b = c->braco;
  switch (c->acao) {
    case JSON_EIXO:
      if (!bracos_angulo_valido(b, c->eixo, c->angulo)) {
        saida_log("Angulo fora dos limites configurados para o servo.");
        return;
      }
      iniciarManual(bracos_mover_eixo(b, c->eixo, c->angulo, ++idBraco));
      return;
    case JSON_ABRIR_GARRA:
    case JSON_FECHAR_GARRA: {
      Pose g;
      const char *nome = c->acao == JSON_ABRIR_GARRA ? POSE_GARRA_ABERTA : POSE_GARRA_FECHADA;
      if (posicoes_ler(b, nome, &g) != ESP_OK) return;
      iniciarManual(bracos_mover_eixo(b, EIXO_GARRA, g.garra, ++idBraco));
      return;
    }
    case JSON_REPOUSO: {
      Pose l, g;
      if (posicoes_ler(b, POSE_REPOUSO, &l) != ESP_OK || posicoes_ler(b, POSE_GARRA_ABERTA, &g) != ESP_OK) return;
      const Pose p = {l.base, l.ombro, l.cotovelo, g.garra};
      iniciarManual(bracos_mover(b, &p, ++idBraco));
      return;
    }
    default:
      return;
  }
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
        iniciarSequencia(sequencia_ciclo());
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
        iniciarSequencia(sequencia_ciclo());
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
        iniciarSequencia(sequencia_retorno());
      } else {
        saida_log("Aguarde o movimento atual terminar.");
      }
      break;

    case EVT_COMANDO_MANUAL:
      // Leituras e parar o carrinho valem em qualquer estado; o resto so com
      // a celula parada.
      if (e->manual.acao == JSON_GET_POSITION) {
        executarGetPosition(&e->manual);
      } else if (e->manual.acao == JSON_GET_SEQUENCE) {
        executarGetSequence();
      } else if (e->manual.acao == JSON_GET_CARRINHO) {
        executarGetCarrinho();
      } else if (e->manual.acao == JSON_CARRINHO_PARAR) {
        carrinho_parar();
      } else if (estado == OCIOSO) {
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
