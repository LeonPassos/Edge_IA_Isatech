// Firmware do carrinho: so aciona o motor. Quem decide quando andar e parar e
// a celula (bracos), que le os fins de curso P1 e P2 e envia MOVER/PARAR por
// ESP-NOW. Regras em shared/protocolo_carrinho.h.
#include <string.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include "Defines.h"
#include "enlace/enlace.h"
#include "motor/motor.h"
#include "protocolo_carrinho.h"

#define PERIODO_MS   10  // watchdog e rampa
#define PRIORIDADE   5
#define TAMANHO_FILA 16

static const char *TAG = "carrinho";

typedef enum { BUSCANDO, PAREADO } Fase;

// Somente a tarefa do carrinho.
static QueueHandle_t fila = NULL;
static Fase fase = BUSCANDO;
static uint8_t canal = 1, proximoCanal = 1;
static uint32_t trocaCanalEm = 0, ultimoContato = 0;
static uint8_t macCelula[MAC_TAMANHO];
static uint16_t sessao = 0, ultimoSeq = 0;
static bool temSeq = false;           // ainda nao aceitou comando nesta sessao
static uint8_t estado = CARRINHO_PARADO, motivo = PARADA_BOOT, sentido = 0;
static uint32_t inicioTrajeto = 0, ultimoMover = 0;

static uint32_t agoraMs(void) {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

static void parar(MotivoParada m) {
  motor_parar();
  if (estado != CARRINHO_PARADO) {
    ESP_LOGI(TAG, "Parado (%s).", m == PARADA_COMANDO ? "comando" : m == PARADA_SEM_SINAL ? "sem sinal" : "tempo maximo");
  }
  estado = CARRINHO_PARADO;
  motivo = m;
}

static void andar(uint8_t s, uint32_t agora) {
  sentido = s;
  estado = s == SENTIDO_P1 ? CARRINHO_INDO_P1 : CARRINHO_INDO_P2;
  inicioTrajeto = ultimoMover = agora;
  motor_acionar((SentidoCarrinho)s, MOTOR_PARTIDA_PCT);
  ESP_LOGI(TAG, "Indo para P%u.", s == SENTIDO_P1 ? 1 : 2);
}

static void responder(void) {
  const MsgCarrinho m = {
    .rede = CARRINHO_REDE,
    .versao = CARRINHO_VERSAO,
    .tipo = MSG_ESTADO,
    .sessao = sessao,
    .seq = ultimoSeq,
    .sentido = sentido,
    .estado = estado,
    .motivo = motivo,
  };
  enlace_enviar(&m);
}

// Diferenca com sinal: funciona na volta do contador de 16 bits.
static int16_t comparar(uint16_t a, uint16_t b) {
  return (int16_t)(a - b);
}

static void tratar(const Recebida *r, uint32_t agora) {
  const MsgCarrinho *m = &r->msg;
  if (m->tipo == MSG_PRESENTE) {
    if (enlace_registrar_celula(r->mac) != ESP_OK) return;
    if (fase == BUSCANDO) ESP_LOGI(TAG, "Celula encontrada no canal %u.", canal);
    fase = PAREADO;
    memcpy(macCelula, r->mac, MAC_TAMANHO);
  } else if (fase != PAREADO || memcmp(r->mac, macCelula, MAC_TAMANHO) != 0) {
    return;  // comando de quem nao e a celula pareada
  }
  ultimoContato = agora;

  if (m->sessao != sessao) {
    // Celula reiniciou: o seq recomeca.
    sessao = m->sessao;
    temSeq = false;
  }
  const bool novo = !temSeq || comparar(m->seq, ultimoSeq) > 0;

  if (m->tipo == MSG_MOVER && (m->sentido == SENTIDO_P1 || m->sentido == SENTIDO_P2)) {
    if (novo) {
      ultimoSeq = m->seq;
      temSeq = true;
      andar(m->sentido, agora);
    } else if (m->seq == ultimoSeq && estado != CARRINHO_PARADO && m->sentido == sentido) {
      ultimoMover = agora;  // mesmo comando: renova o watchdog
    }
    // Parado com o mesmo seq (watchdog ou tempo): so anda com um seq novo.
  } else if (m->tipo == MSG_PARAR && (novo || m->seq == ultimoSeq)) {
    ultimoSeq = m->seq;
    temSeq = true;
    parar(PARADA_COMANDO);
  }
  responder();
}

static void controlar(uint32_t agora) {
  if (estado != CARRINHO_PARADO) {
    const uint32_t decorrido = agora - inicioTrajeto;
    if (agora - ultimoMover > CARRINHO_WATCHDOG_MS) {
      parar(PARADA_SEM_SINAL);
    } else if (decorrido > CARRINHO_PERCURSO_MAX_MS) {
      parar(PARADA_TEMPO);
    } else {
      // Rampa linear de PARTIDA ate VELOCIDADE.
      uint32_t pct = MOTOR_VELOCIDADE_PCT;
      if (decorrido < MOTOR_RAMPA_MS) {
        pct = MOTOR_PARTIDA_PCT + (MOTOR_VELOCIDADE_PCT - MOTOR_PARTIDA_PCT) * decorrido / MOTOR_RAMPA_MS;
      }
      motor_acionar((SentidoCarrinho)sentido, (uint8_t)pct);
    }
  }

  if (fase == PAREADO && agora - ultimoContato > CARRINHO_SEM_CONTATO_MS) {
    parar(PARADA_SEM_SINAL);
    fase = BUSCANDO;
    trocaCanalEm = agora;
    proximoCanal = canal;  // procura de novo, a partir do canal em que estava
    ESP_LOGW(TAG, "Sem contato com a celula. Procurando...");
  }
  if (fase == BUSCANDO && (int32_t)(agora - trocaCanalEm) >= 0) {
    // Fica CARRINHO_BUSCA_CANAL_MS em cada canal esperando PRESENTE.
    canal = proximoCanal;
    proximoCanal = canal >= CARRINHO_CANAL_MAX ? 1 : canal + 1;
    enlace_procurar(canal);
    trocaCanalEm = agora + CARRINHO_BUSCA_CANAL_MS;
  }
}

static void task_carrinho(void *arg) {
  (void)arg;
  for (;;) {
    Recebida r;
    const bool chegou = xQueueReceive(fila, &r, pdMS_TO_TICKS(PERIODO_MS)) == pdTRUE;
    const uint32_t agora = agoraMs();
    if (chegou) tratar(&r, agora);
    controlar(agora);
  }
}

void app_main(void) {
  // Motor primeiro: parado desde o boot.
  if (motor_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao configurar o motor. Verifique os pinos em Defines.h.");
    return;
  }
  fila = xQueueCreate(TAMANHO_FILA, sizeof(Recebida));
  if (fila == NULL) {
    ESP_LOGE(TAG, "Sem memoria para a fila.");
    return;
  }
  if (enlace_init(fila) != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao iniciar Wi-Fi/ESP-NOW. Reinicie o carrinho.");
    return;
  }
  if (xTaskCreate(task_carrinho, "Carrinho", 4096, NULL, PRIORIDADE, NULL) != pdPASS) {
    ESP_LOGE(TAG, "Sem memoria para a tarefa.");
    return;
  }
  ESP_LOGI(TAG, "Carrinho pronto. Procurando a celula...");
}
