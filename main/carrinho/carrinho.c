#include "carrinho/carrinho.h"
#include "fimcurso/fimcurso.h"
#include "saida/saida.h"
#include <esp_now.h>
#include <esp_random.h>

#define PRIORIDADE  6  // acima dos bracos: a parada no fim de curso vem primeiro
#define NUCLEO      1
#define TAMANHO_FILA 16

// Sem ESTADO do carrinho por este tempo enquanto anda: a celula desiste e
// para de reenviar MOVER (o watchdog do carrinho completa a parada).
#define SEM_RESPOSTA_MS     1000
#define PARAR_REENVIOS      5   // PARAR repetido ate o carrinho confirmar
#define PARAR_INTERVALO_MS  20

static const char *TAG = "carrinho";

typedef enum { ITEM_IR, ITEM_PARAR, ITEM_RECEBIDO } TipoItem;

typedef struct {
  TipoItem tipo;
  uint8_t sentido;                 // ITEM_IR
  uint8_t mac[ESP_NOW_ETH_ALEN];   // ITEM_RECEBIDO
  MsgCarrinho msg;                 // ITEM_RECEBIDO
} Item;

typedef struct {
  bool bruto, estavel;
  uint32_t mudouEm;
} Chave;

static QueueHandle_t fila = NULL;

// Copia da situacao para outras tarefas.
static portMUX_TYPE trava = portMUX_INITIALIZER_UNLOCKED;
static SituacaoCarrinho publica;

// Abaixo: somente a tarefa do carrinho.
static SituacaoCarrinho s;
static Chave chaveP1, chaveP2;
static uint8_t macCarrinho[ESP_NOW_ETH_ALEN];
static bool temPeer = false;
static uint16_t sessao = 0, seq = 0;
static uint32_t ultimoContato = 0, ultimoEnvio = 0, inicioTrajeto = 0;
static uint8_t paradasPendentes = 0;

static uint32_t agoraMs(void) {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

static const char *nomePosicao(uint8_t sentido) {
  return sentido == SENTIDO_P1 ? "P1" : "P2";
}

const char *carrinho_nome_estado(uint8_t estado) {
  switch (estado) {
    case CARRINHO_PARADO:  return "parado";
    case CARRINHO_INDO_P1: return "indo_p1";
    case CARRINHO_INDO_P2: return "indo_p2";
    default:               return "?";
  }
}

const char *carrinho_nome_motivo(uint8_t motivo) {
  switch (motivo) {
    case PARADA_BOOT:      return "boot";
    case PARADA_COMANDO:   return "comando";
    case PARADA_SEM_SINAL: return "sem_sinal";
    case PARADA_TEMPO:     return "tempo_maximo";
    default:               return "?";
  }
}

// ------------------------------------------------------------------ radio

// Executado na tarefa do Wi-Fi: so valida e repassa.
static void aoReceber(const esp_now_recv_info_t *info, const uint8_t *dados, int tamanho) {
  if (tamanho != sizeof(MsgCarrinho)) return;
  Item item = {.tipo = ITEM_RECEBIDO};
  memcpy(&item.msg, dados, sizeof(MsgCarrinho));
  if (item.msg.rede != CARRINHO_REDE || item.msg.versao != CARRINHO_VERSAO) return;
  if (item.msg.tipo != MSG_PROCURA && item.msg.tipo != MSG_ESTADO) return;
  memcpy(item.mac, info->src_addr, ESP_NOW_ETH_ALEN);
  xQueueSend(fila, &item, 0);  // fila cheia: a proxima mensagem chega em 50 ms
}

static void enviar(uint8_t tipo) {
  if (!temPeer) return;
  const MsgCarrinho m = {
    .rede = CARRINHO_REDE,
    .versao = CARRINHO_VERSAO,
    .tipo = tipo,
    .sessao = sessao,
    .seq = seq,
    .sentido = s.sentido,
  };
  const esp_err_t erro = esp_now_send(macCarrinho, (const uint8_t *)&m, sizeof(m));
  if (erro != ESP_OK) ESP_LOGW(TAG, "esp_now_send: %s", esp_err_to_name(erro));
  ultimoEnvio = agoraMs();
}

// Um carrinho por vez: um MAC novo substitui o anterior.
static void registrarCarrinho(const uint8_t mac[ESP_NOW_ETH_ALEN]) {
  if (temPeer && memcmp(mac, macCarrinho, ESP_NOW_ETH_ALEN) == 0) return;
  if (temPeer) esp_now_del_peer(macCarrinho);
  esp_now_peer_info_t peer = {
    .channel = 0,  // canal atual (o do roteador)
    .ifidx = WIFI_IF_STA,
    .encrypt = false,
  };
  memcpy(peer.peer_addr, mac, ESP_NOW_ETH_ALEN);
  const esp_err_t erro = esp_now_add_peer(&peer);
  if (erro != ESP_OK) {
    ESP_LOGE(TAG, "esp_now_add_peer: %s", esp_err_to_name(erro));
    temPeer = false;
    return;
  }
  memcpy(macCarrinho, mac, ESP_NOW_ETH_ALEN);
  temPeer = true;
}

// -------------------------------------------------------------- comandos

static void parar(void) {
  ++seq;
  s.movendo = false;
  paradasPendentes = PARAR_REENVIOS;
  enviar(MSG_PARAR);
}

static void ir(uint8_t sentido) {
  const char *destino = nomePosicao(sentido);
  if (s.falhaFimCurso) {
    saida_log("Carrinho nao movido: P1 e P2 acionados juntos. Verifique os fins de curso.");
    return;
  }
  if (!s.conectado) {
    saida_log("Carrinho nao movido: carrinho sem conexao ESP-NOW.");
    return;
  }
  if ((sentido == SENTIDO_P1 && chaveP1.bruto) || (sentido == SENTIDO_P2 && chaveP2.bruto)) {
    saida_logf("Carrinho ja esta em %s.", destino);
    return;
  }
  if (s.movendo && s.sentido == sentido) {
    saida_logf("Carrinho ja esta indo para %s.", destino);
    return;
  }
  ++seq;
  s.movendo = true;
  s.sentido = sentido;
  paradasPendentes = 0;
  inicioTrajeto = agoraMs();
  enviar(MSG_MOVER);
  saida_logf("Carrinho indo para %s.", destino);
}

static void tratarRecebido(const Item *item) {
  const MsgCarrinho *m = &item->msg;
  if (m->tipo == MSG_PROCURA) {
    registrarCarrinho(item->mac);
    enviar(MSG_PRESENTE);
    return;
  }
  // ESTADO: so do carrinho registrado e desta sessao.
  if (!temPeer || memcmp(item->mac, macCarrinho, ESP_NOW_ETH_ALEN) != 0 || m->sessao != sessao) return;
  ultimoContato = agoraMs();
  s.estadoRemoto = m->estado;
  s.motivoRemoto = m->motivo;
  if (!s.conectado) {
    s.conectado = true;
    uint8_t canal = 0;
    wifi_second_chan_t secundario;
    esp_wifi_get_channel(&canal, &secundario);
    saida_logf("Carrinho conectado: " MACSTR ", canal %u.", MAC2STR(macCarrinho), canal);
  }
  if (m->seq != seq || m->estado != CARRINHO_PARADO) return;
  paradasPendentes = 0;  // PARAR confirmado
  if (s.movendo) {
    // Aceitou o MOVER atual e parou sem a celula pedir.
    s.movendo = false;
    saida_logf("Falha: o carrinho parou sozinho antes de %s (%s).",
               nomePosicao(s.sentido), carrinho_nome_motivo(m->motivo));
  }
}

// ------------------------------------------------------------------ tarefa

static void filtrar(Chave *c, bool bruto, uint32_t agora) {
  if (bruto != c->bruto) {
    c->bruto = bruto;
    c->mudouEm = agora;
  }
  if (agora - c->mudouEm >= FIM_CURSO_DEBOUNCE_MS) c->estavel = bruto;
}

static void verificarFimCurso(uint32_t agora) {
  bool p1, p2;
  fimcurso_ler(&p1, &p2);

  // Parada sem debounce: o primeiro contato do destino ja basta.
  if (s.movendo && ((s.sentido == SENTIDO_P1 && p1) || (s.sentido == SENTIDO_P2 && p2))) {
    parar();
    saida_logf("Carrinho chegou em %s.", nomePosicao(s.sentido));
  }

  filtrar(&chaveP1, p1, agora);
  filtrar(&chaveP2, p2, agora);
  s.p1 = chaveP1.estavel;
  s.p2 = chaveP2.estavel;

  const bool falha = s.p1 && s.p2;
  if (falha && !s.falhaFimCurso) {
    if (s.movendo) parar();
    saida_log("Falha: P1 e P2 acionados juntos. Fio rompido ou fim de curso desconectado?");
  } else if (!falha && s.falhaFimCurso) {
    saida_log("Fins de curso normalizados.");
  }
  s.falhaFimCurso = falha;
}

static void manterEnlace(uint32_t agora) {
  if (s.movendo) {
    if (agora - inicioTrajeto > CARRINHO_PERCURSO_MAX_MS) {
      parar();
      saida_logf("Falha: o carrinho nao chegou em %s em %u ms. Parado.",
                 nomePosicao(s.sentido), (unsigned)CARRINHO_PERCURSO_MAX_MS);
    } else if (agora - ultimoContato > SEM_RESPOSTA_MS) {
      parar();
      saida_log("Falha: carrinho sem resposta durante o trajeto. Parado.");
    } else if (agora - ultimoEnvio >= CARRINHO_MOVER_REENVIO_MS) {
      enviar(MSG_MOVER);
    }
  } else if (paradasPendentes > 0) {
    if (agora - ultimoEnvio >= PARAR_INTERVALO_MS) {
      --paradasPendentes;
      enviar(MSG_PARAR);
    }
  } else if (temPeer && agora - ultimoEnvio >= CARRINHO_PRESENCA_MS) {
    enviar(MSG_PRESENTE);
  }

  if (s.conectado && agora - ultimoContato > CARRINHO_SEM_CONTATO_MS) {
    s.conectado = false;
    saida_log("Carrinho sem resposta: conexao ESP-NOW perdida.");
  }
}

static void task_carrinho(void *arg) {
  (void)arg;
  for (;;) {
    // Acorda com um pedido, uma mensagem do carrinho ou a cada CARRINHO_PERIODO_MS.
    // Os fins de curso sao lidos em toda volta.
    Item item;
    if (xQueueReceive(fila, &item, pdMS_TO_TICKS(CARRINHO_PERIODO_MS)) == pdTRUE) {
      switch (item.tipo) {
        case ITEM_IR:
          ir(item.sentido);
          break;
        case ITEM_PARAR:
          if (s.movendo) saida_log("Carrinho parado por comando.");
          parar();
          break;
        case ITEM_RECEBIDO:
          tratarRecebido(&item);
          break;
      }
    }

    const uint32_t agora = agoraMs();
    verificarFimCurso(agora);
    manterEnlace(agora);

    taskENTER_CRITICAL(&trava);
    publica = s;
    taskEXIT_CRITICAL(&trava);
  }
}

// ------------------------------------------------------------------- API

void carrinho_ir(SentidoCarrinho sentido) {
  const Item item = {.tipo = ITEM_IR, .sentido = (uint8_t)sentido};
  if (fila == NULL || xQueueSend(fila, &item, 0) != pdTRUE) saida_log("Fila do carrinho cheia.");
}

void carrinho_parar(void) {
  const Item item = {.tipo = ITEM_PARAR};
  // Parar passa na frente; sem vaga, o watchdog do carrinho ainda para.
  if (fila == NULL || xQueueSendToFront(fila, &item, 0) != pdTRUE) saida_log("Fila do carrinho cheia.");
}

void carrinho_situacao(SituacaoCarrinho *out) {
  taskENTER_CRITICAL(&trava);
  *out = publica;
  taskEXIT_CRITICAL(&trava);
}

esp_err_t carrinho_init(void) {
  esp_err_t erro = fimcurso_init();
  if (erro != ESP_OK) return erro;

  // Estado inicial dos fins de curso sem esperar o debounce.
  bool p1, p2;
  fimcurso_ler(&p1, &p2);
  const uint32_t agora = agoraMs();
  chaveP1 = (Chave){p1, p1, agora};
  chaveP2 = (Chave){p2, p2, agora};
  s = (SituacaoCarrinho){.p1 = p1, .p2 = p2, .falhaFimCurso = p1 && p2};
  publica = s;
  if (s.falhaFimCurso) saida_log("Fins de curso P1 e P2 acionados no boot: verifique a ligacao.");

  sessao = (uint16_t)esp_random();
  fila = xQueueCreate(TAMANHO_FILA, sizeof(Item));
  if (fila == NULL) return ESP_ERR_NO_MEM;

  erro = esp_now_init();
  if (erro != ESP_OK) return erro;
  erro = esp_now_register_recv_cb(aoReceber);
  if (erro != ESP_OK) return erro;

  if (xTaskCreatePinnedToCore(task_carrinho, "Carrinho", 3072, NULL, PRIORIDADE, NULL, NUCLEO) != pdPASS) {
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}
