#include "bracos/bracos.h"
#include "eventos/eventos.h"
#include "posicoes/posicoes.h"

#define BRACOS_ATIVOS 2
#define PRIORIDADE    5
#define NUCLEO        1
#define TAMANHO_FILA  4

static const char *TAG = "bracos";

// ESP32 DevKit classica. Ordem: BASE, OMBRO, COTOVELO, GARRA.
typedef struct {
  const char *nome;
  int pino;
  int minimo;
  int maximo;
  int inicial;
} ServoCfg;

static const ServoCfg CFG_BRACO_1[4] = {
  {"Base",     18, 0, 180, 90},
  {"Ombro",    19, 0, 180, 90},
  {"Cotovelo", 23, 0, 180, 50},
  {"Garra",    12, 0, 180, 90},  // GPIO 12 e strapping: nivel alto no boot impede a partida.
};
static const ServoCfg CFG_BRACO_2[4] = {
  {"Base",     14, 0, 180, 90},
  {"Ombro",    27, 0, 180, 90},
  {"Cotovelo", 26, 0, 180, 90},
  {"Garra",    25, 0, 180, 90},
};
static const ServoCfg *const CONFIG_BRACOS[2] = {CFG_BRACO_1, CFG_BRACO_2};
static_assert(BRACOS_ATIVOS >= 1 && BRACOS_ATIVOS <= 2, "Use um ou dois bracos");
static_assert(BRACOS_ATIVOS * 4 <= LEDC_CHANNEL_MAX, "Canais LEDC insuficientes");

typedef enum { PEDIDO_POSE, PEDIDO_EIXO, PEDIDO_PARAR } TipoPedido;

typedef struct {
  TipoPedido tipo;
  uint8_t braco;
  uint8_t eixo;
  int angulo;
  Pose pose;
  uint32_t id;
} Pedido;

static QueueHandle_t fila = NULL;

// Protege posicao[][]: escrita pela tarefa dos bracos, lida por get_position.
static portMUX_TYPE travaPosicao = portMUX_INITIALIZER_UNLOCKED;

// Estado abaixo: acessado somente pela tarefa dos bracos (apos o init),
// exceto posicao[][], que get_position le sob travaPosicao.
static Servo servos[2][4];
static int posicao[2][4];
static int origem[4], destino[4];
static uint8_t bracoMovendo = 0;
static uint32_t idMovimento = 0;
static uint32_t inicioMovimento = 0, duracaoMovimento = 0;
static uint32_t duracaoOutrosEixos = 0, duracaoGarra = 0;
static bool emMovimento = false;

static uint32_t tempoAtualMs(void) {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

uint8_t bracos_ativos(void) {
  return BRACOS_ATIVOS;
}

bool bracos_angulo_valido(uint8_t braco, uint8_t eixo, int angulo) {
  if (braco >= BRACOS_ATIVOS || eixo > EIXO_GARRA) return false;
  const ServoCfg *c = &CONFIG_BRACOS[braco][eixo];
  return angulo >= c->minimo && angulo <= c->maximo;
}

static void iniciarMovimento(uint8_t braco, const int alvo[4], uint32_t id) {
  int maiorDeslocamento = 0;
  for (uint8_t eixo = 0; eixo < 4; ++eixo) {
    origem[eixo] = posicao[braco][eixo];
    const ServoCfg *c = &CONFIG_BRACOS[braco][eixo];
    int d = alvo[eixo];
    if (d < c->minimo) d = c->minimo;
    if (d > c->maximo) d = c->maximo;
    destino[eixo] = d;
    const int deslocamento = abs(destino[eixo] - origem[eixo]);
    if (deslocamento > maiorDeslocamento) maiorDeslocamento = deslocamento;
  }

  bracoMovendo = braco;
  idMovimento = id;
  // Smoothstep tem velocidade maxima 1,5 vezes a velocidade media.
  duracaoMovimento = (uint32_t)(1500.0f * maiorDeslocamento / VELOCIDADE_GRAUS_S);
  if (duracaoMovimento < 1) duracaoMovimento = 1;
  duracaoOutrosEixos = duracaoMovimento;
  duracaoGarra = duracaoMovimento;
  // Somente a garra 2, ao se mover no sentido de fechamento.
  const int deslocamentoGarra = destino[EIXO_GARRA] - origem[EIXO_GARRA];
  Pose aberta = {0}, fechada = {0};
  const bool garras = braco == 1 &&
      posicoes_ler(1, POSE_GARRA_ABERTA, &aberta) == ESP_OK &&
      posicoes_ler(1, POSE_GARRA_FECHADA, &fechada) == ESP_OK;
  if (garras &&
      ((fechada.garra < aberta.garra && deslocamentoGarra < 0) ||
       (fechada.garra > aberta.garra && deslocamentoGarra > 0))) {
    const uint32_t duracaoFechamento = (uint32_t)(1500.0f * abs(deslocamentoGarra) / VELOCIDADE_FECHAR_GARRA_2_GRAUS_S);
    if (duracaoFechamento > duracaoGarra) duracaoGarra = duracaoFechamento;
    if (duracaoGarra > duracaoMovimento) duracaoMovimento = duracaoGarra;
  }
  inicioMovimento = tempoAtualMs();
  emMovimento = true;
}

static void atualizarMovimento(void) {
  const uint32_t decorrido = tempoAtualMs() - inicioMovimento;
  int angulos[4];
  for (uint8_t eixo = 0; eixo < 4; ++eixo) {
    const uint32_t duracao = eixo == EIXO_GARRA ? duracaoGarra : duracaoOutrosEixos;
    const float t = decorrido >= duracao ? 1.0f : (float)decorrido / duracao;
    const float suave = t * t * (3.0f - 2.0f * t);
    angulos[eixo] = (int)lroundf(origem[eixo] + (destino[eixo] - origem[eixo]) * suave);
    servo_Set_Angle(&servos[bracoMovendo][eixo], angulos[eixo]);
  }
  portENTER_CRITICAL(&travaPosicao);
  memcpy(posicao[bracoMovendo], angulos, sizeof(angulos));
  portEXIT_CRITICAL(&travaPosicao);
  if (decorrido >= duracaoMovimento) {
    emMovimento = false;
    const Evento e = {.tipo = EVT_BRACO_CONCLUIDO, .id = idMovimento};
    if (!eventos_enviar(&e, 100)) ESP_LOGE(TAG, "Fila de eventos cheia: conclusao perdida.");
  }
}

static void tratarPedido(const Pedido *p) {
  switch (p->tipo) {
    case PEDIDO_POSE: {
      const int alvo[4] = {p->pose.base, p->pose.ombro, p->pose.cotovelo, p->pose.garra};
      iniciarMovimento(p->braco, alvo, p->id);
      break;
    }
    case PEDIDO_EIXO: {
      int alvo[4] = {posicao[p->braco][0], posicao[p->braco][1], posicao[p->braco][2], posicao[p->braco][3]};
      alvo[p->eixo] = p->angulo;
      iniciarMovimento(p->braco, alvo, p->id);
      break;
    }
    case PEDIDO_PARAR:
      emMovimento = false;
      break;
  }
}

// Ociosa: dorme ate chegar um pedido. Em movimento: atualiza a cada
// ATUALIZACAO_SERVO_MS (periodo do PWM de 50 Hz). A interpolacao usa o tempo
// real decorrido, entao atrasos do escalonador nao alteram a trajetoria.
static void task_bracos(void *arg) {
  (void)arg;
  Pedido p;
  for (;;) {
    const TickType_t espera = emMovimento ? pdMS_TO_TICKS(ATUALIZACAO_SERVO_MS) : portMAX_DELAY;
    if (xQueueReceive(fila, &p, espera) == pdTRUE) tratarPedido(&p);
    if (emMovimento) atualizarMovimento();
  }
}

static bool enviarPedido(const Pedido *p) {
  if (p->braco >= BRACOS_ATIVOS || p->eixo > EIXO_GARRA) return false;
  return fila != NULL && xQueueSend(fila, p, 0) == pdTRUE;
}

bool bracos_mover(uint8_t braco, const Pose *pose, uint32_t id) {
  const Pedido p = {.tipo = PEDIDO_POSE, .braco = braco, .pose = *pose, .id = id};
  return enviarPedido(&p);
}

bool bracos_mover_eixo(uint8_t braco, uint8_t eixo, int angulo, uint32_t id) {
  const Pedido p = {.tipo = PEDIDO_EIXO, .braco = braco, .eixo = eixo, .angulo = angulo, .id = id};
  return enviarPedido(&p);
}

esp_err_t get_position(uint8_t braco, Pose *angulos) {
  if (braco >= BRACOS_ATIVOS || angulos == NULL) return ESP_ERR_INVALID_ARG;
  portENTER_CRITICAL(&travaPosicao);
  *angulos = (Pose){posicao[braco][0], posicao[braco][1], posicao[braco][2], posicao[braco][3]};
  portEXIT_CRITICAL(&travaPosicao);
  return ESP_OK;
}

void bracos_parar(void) {
  if (fila == NULL) return;
  // Descarta pedidos pendentes, para o parar nao ser seguido de um movimento antigo.
  xQueueReset(fila);
  const Pedido p = {.tipo = PEDIDO_PARAR};
  xQueueSend(fila, &p, 0);
}

static bool configuracaoValida(void) {
  bool valida = true;
  for (uint8_t b = 0; b < BRACOS_ATIVOS; ++b) {
    for (uint8_t eixo = 0; eixo < 4; ++eixo) {
      const ServoCfg *c = &CONFIG_BRACOS[b][eixo];
      if (c->pino < 0 || !GPIO_IS_VALID_OUTPUT_GPIO(c->pino) ||
          c->pino == PIN_RELE || c->pino == PIN_BOTAO ||
          c->minimo < 0 || c->maximo > 180 || c->minimo > c->maximo ||
          c->inicial < c->minimo || c->inicial > c->maximo) valida = false;
      for (uint8_t anterior = 0; anterior < b * 4 + eixo; ++anterior) {
        if (c->pino == CONFIG_BRACOS[anterior / 4][anterior % 4].pino) valida = false;
      }
    }
  }
  return valida;
}

esp_err_t bracos_init(void) {
  if (fila != NULL) return ESP_ERR_INVALID_STATE;
  // Validar antes de conectar qualquer servo.
  if (!configuracaoValida()) {
    ESP_LOGE(TAG, "Configuracao invalida: confira pinos exclusivos, limites e posicoes iniciais.");
    return ESP_ERR_INVALID_ARG;
  }

  for (uint8_t b = 0; b < BRACOS_ATIVOS; ++b) {
    for (uint8_t eixo = 0; eixo < 4; ++eixo) {
      const ServoCfg *c = &CONFIG_BRACOS[b][eixo];
      if (!servo_init(&servos[b][eixo], c->pino, (ledc_channel_t)(b * 4 + eixo), SERVO_MIN_US, SERVO_MAX_US)) {
        ESP_LOGE(TAG, "Falha ao conectar o servo %s do braco %u.", c->nome, b + 1);
        return ESP_FAIL;
      }
      // Sem sensor de posicao, a primeira referencia e o angulo inicial configurado.
      posicao[b][eixo] = c->inicial;
      servo_Set_Angle(&servos[b][eixo], c->inicial);
    }
  }

  fila = xQueueCreate(TAMANHO_FILA, sizeof(Pedido));
  if (fila == NULL) return ESP_ERR_NO_MEM;
  if (xTaskCreatePinnedToCore(task_bracos, "Bracos", 4096, NULL, PRIORIDADE, NULL, NUCLEO) != pdPASS) {
    vQueueDelete(fila);
    fila = NULL;
    return ESP_ERR_NO_MEM;
  }
  ESP_LOGI(TAG, "Servos conectados nas posicoes iniciais.");
  return ESP_OK;
}
