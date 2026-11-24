
#include "main.h"

static const char *TAG = "main";

static const ServoCfg cfg[4] = {
  //o de vdd é o primeiro 
  {"Base",     18, 0, 180, 90},
  {"Ombro",    19, 0, 180, 120},
  {"Cotovelo", 23, 0, 180, 90},
  {"Garra",    12, 0, 180, 90}
  // {"Base",     16, 0, 180, 90},
  // {"Ombro",    17, 0, 180, 90},
  // {"Cotovelo", 21, 0, 180, 90},
  // {"Garra",    23, 0, 180, 90}
};
static const ServoCfg cfgSegundoBraco[4] = {
  
  {"Base",     14, 0, 180, 90},
  {"Ombro",    27, 0, 180, 150},
  {"Cotovelo", 26, 0, 180, 50},
  {"Garra",    25, 0, 180, 90}
  // {"Base",     13, 0, 180, 90},
  // {"Ombro",    14, 0, 180, 120},
  // {"Cotovelo", 27, 0, 180, 30},
  // {"Garra",    26, 0, 180, 90}
};

static const ServoCfg *const CONFIG_BRACOS[2] = {cfg, cfgSegundoBraco};
#define BRACOS_ATIVOS 2
static_assert(BRACOS_ATIVOS >= 1 && BRACOS_ATIVOS <= 2, "Use um ou dois bracos");
static_assert(BRACOS_ATIVOS * 4 <= LEDC_CHANNEL_MAX, "Canais LEDC insuficientes");


static TaskHandle_t controleHandle = NULL;
static QueueHandle_t filaMensagens = NULL;
static QueueHandle_t filaComandos = NULL;
static Servo servos[2][4];
static int posicao[2][4] = {0}, origem[4] = {0}, destino[4] = {0};
static size_t proximaEtapa = 0;
static uint8_t bracoMovendo = 0;
static uint32_t inicioMovimento = 0, duracaoMovimento = 0, ultimaAtualizacao = 0, inicio = 0, espera = 0;
static uint32_t duracaoOutrosEixos = 0, duracaoGarra = 0;
static bool esteiraLigada = false, executando = false, emMovimento = false;


static uint32_t tempoAtualMs(void) {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

static TickType_t ticks(uint32_t ms) {
  const TickType_t t = pdMS_TO_TICKS(ms);
  return t > 0 ? t : 1;
}

static void enfileirar(const char *topico, const char *texto, uint8_t qos) {
  const Mensagem m = {.topico = topico, .texto = texto, .qos = qos};
  if (filaMensagens != NULL) xQueueSend(filaMensagens, &m, 0);
}

static void registrar(const char *mensagem) {
  enfileirar(TOPICO_LOG, mensagem, 0);
}

// Publicar pode bloquear; taskLog faz o envio, nunca a tarefa de controle.
static void enviarCarrinho(const char *comando) {
  enfileirar(TOPICO_CARRINHO, comando, 1);
}

// O braco que nao recebe comando mantem sua ultima posicao.
static const Etapa SEQUENCIA[] = {
  {MOVER, 0, {REPOUSO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: repouso."},
  {MOVER, 1, {REPOUSO_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: repouso."},
  {MOVER, 0, {ACIMA_CUBO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: acima do cubo."},
  {MOVER, 0, {DESCER_PARA_CUBO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: descer para pegar."},
  {MOVER, 0, {PEGA_CUBO, ABERTA_1}, MOVIMENTO_MS, "Braco 1: pegar cubo."},
  {GARRA, 0, {0, 0, 0, FECHADA_1}, GARRA_MS, "Braco 1: fechar garra."},
  {MOVER, 0, {ACIMA_CUBO, FECHADA_1}, MOVIMENTO_MS, "Braco 1: levantar cubo."},
  {MOVER, 0, {ACIMA_ESTEIRA_1, FECHADA_1}, MOVIMENTO_MS, "Braco 1: acima da esteira."},
  {MOVER, 0, {ENTREGA_ESTEIRA, FECHADA_1}, MOVIMENTO_MS, "Braco 1: baixar cubo."},
  {GARRA, 0, {0, 0, 0, ABERTA_1}, GARRA_MS, "Braco 1: soltar cubo."},
  {MOVER, 0, {ACIMA_ESTEIRA_1, ABERTA_1}, MOVIMENTO_MS, "Braco 1: levantar vazio."},
  {MOVER, 0, {REPOUSO, FECHADA_1}, MOVIMENTO_MS, "Braco 1: liberar esteira."},
  {LIGAR_ESTEIRA, 0, {0, 0, 0, 0}, ESTEIRA_MS, "Esteira ligada."},
  {DESLIGAR_ESTEIRA, 0, {0, 0, 0, 0}, ACOMODAR_MS, "Aguardando parada da esteira."},
  {MOVER, 1, {PARA_ESTEIRA_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: acima do cubo."},
  {MOVER, 1, {PEGA_CUBO_ESTEIRA_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: descer para pegar."},
  {GARRA, 1, {0, 0, 0, FECHADA_2}, MOVIMENTO_MS, "Braco 2: fechar garra."},
  {MOVER, 1, {ACIMA_ESTEIRA_2, FECHADA_2}, MOVIMENTO_MS, "Braco 2: levantar cubo."},
  {MOVER, 1, {ACIMA_ESTEIRA_2, FECHADA_2}, MOVIMENTO_MS, "Braco 2: acima da saida."},
  {MOVER, 1, {ENTREGA_SAIDA, FECHADA_2}, MOVIMENTO_MS, "Braco 2: baixar cubo."},
  {GARRA, 1, {0, 0, 0, ABERTA_2}, GARRA_MS, "Braco 2: soltar cubo."},
  {MOVER, 1, {PARA_ESTEIRA_2, ABERTA_2}, MOVIMENTO_MS, "Braco 2: levantar vazio."},
  {MOVER, 1, {REPOUSO_2, FECHADA_2}, MOVIMENTO_MS, "Braco 2: retornar."}
};
#define TOTAL_ETAPAS (sizeof(SEQUENCIA) / sizeof(SEQUENCIA[0]))

static void pararEsteira(void) {
  gpio_set_level(PIN_RELE, RELE_DESLIGADO);
  esteiraLigada = false;
}

static void iniciarEsteira(void) {
  gpio_set_level(PIN_RELE, RELE_LIGADO);
  esteiraLigada = true;
}

static bool busy_control(void) {
  return executando || emMovimento;
}

static void cancel_op(const char *msg) {
  pararEsteira();
  executando = false;
  emMovimento = false;
  xQueueReset(filaComandos);
  registrar(msg);
}

static void mover(uint8_t braco, const Pose *p) {
  const int alvo[4] = {p->base, p->ombro, p->cotovelo, p->garra};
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
  // Smoothstep tem velocidade maxima 1,5 vezes a velocidade media.
  duracaoMovimento = (uint32_t)(1500.0f * maiorDeslocamento / VELOCIDADE_GRAUS_S);
  if (duracaoMovimento < 1) duracaoMovimento = 1;
  duracaoOutrosEixos = duracaoMovimento;
  duracaoGarra = duracaoMovimento;
  // Somente a garra 2, ao se mover no sentido de fechamento.
  const int deslocamentoGarra = destino[3] - origem[3];
  if (braco == 1 &&
      ((FECHADA_2 < ABERTA_2 && deslocamentoGarra < 0) ||
       (FECHADA_2 > ABERTA_2 && deslocamentoGarra > 0))) {
    const uint32_t duracaoFechamento = (uint32_t)(1500.0f * abs(deslocamentoGarra) / VELOCIDADE_FECHAR_GARRA_2_GRAUS_S);
    if (duracaoFechamento > duracaoGarra) duracaoGarra = duracaoFechamento;
    if (duracaoGarra > duracaoMovimento) duracaoMovimento = duracaoGarra;
  }
  inicioMovimento = tempoAtualMs();
  ultimaAtualizacao = inicioMovimento;
  emMovimento = true;
}

static void atualizarMovimento(void) {
  if (!emMovimento) return;
  const uint32_t agora = tempoAtualMs();
  const uint32_t decorrido = agora - inicioMovimento;
  if (decorrido < duracaoMovimento && agora - ultimaAtualizacao < ATUALIZACAO_SERVO_MS) return;
  ultimaAtualizacao = agora;
  for (uint8_t eixo = 0; eixo < 4; ++eixo) {
    const uint32_t duracao = eixo == 3 ? duracaoGarra : duracaoOutrosEixos;
    const float t = decorrido >= duracao ? 1.0f : (float)decorrido / duracao;
    const float suave = t * t * (3.0f - 2.0f * t);
    const int angulo = (int)lroundf(origem[eixo] + (destino[eixo] - origem[eixo]) * suave);
    posicao[bracoMovendo][eixo] = angulo;
    servo_Set_Angle(&servos[bracoMovendo][eixo], angulo);
  }
  if (decorrido >= duracaoMovimento) {
    emMovimento = false;
    inicio = agora; // Tempo de acomodacao contado depois do movimento.
  }
}

static void atualizar(void) {
  if (!executando || emMovimento || (uint32_t)(tempoAtualMs() - inicio) < espera) return;
  while (proximaEtapa < TOTAL_ETAPAS && (SEQUENCIA[proximaEtapa].acao == MOVER || SEQUENCIA[proximaEtapa].acao == GARRA) && SEQUENCIA[proximaEtapa].braco >= BRACOS_ATIVOS) ++proximaEtapa;
  if (proximaEtapa >= TOTAL_ETAPAS) {
    pararEsteira();
    executando = false;
    enviarCarrinho("Finalizar");
    registrar("Ciclo concluido. Envie i para repetir.");
    return;
  }

  const Etapa *e = &SEQUENCIA[proximaEtapa++];
  switch (e->acao) {
    case MOVER: mover(e->braco, &e->pose); 
      break;
    case GARRA:
      mover(e->braco, &(Pose){posicao[e->braco][0], posicao[e->braco][1], posicao[e->braco][2], e->pose.garra});
      break;
    case LIGAR_ESTEIRA:
      iniciarEsteira();
      break;
    case DESLIGAR_ESTEIRA:
      pararEsteira();
      // O cubo chegou ao fim da esteira: o carrinho pode iniciar a entrega.
      enviarCarrinho("Iniciar");
      break;
  }

  registrar(e->mensagem);
  inicio = tempoAtualMs();
  espera = e->tempo;
}

esp_err_t config_pins(void){
  esp_err_t ret;
  bool done = true;

  // Nivel definido antes de habilitar a saida: o rele nao pulsa no boot.
  gpio_set_level(PIN_RELE, RELE_DESLIGADO);
  gpio_config_t io = {0};
  io.pin_bit_mask = 1ULL << PIN_RELE;
  io.mode = GPIO_MODE_OUTPUT;
  io.pull_up_en = GPIO_PULLUP_ENABLE;
  io.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io.intr_type = GPIO_INTR_DISABLE;
  ret = gpio_config(&io);
  if(ret != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao configurar pino do rele.");
    return ret;
  }
  pararEsteira();

  // Validar antes de conectar qualquer servo.
  for (uint8_t b = 0; b < BRACOS_ATIVOS; ++b) {
    for (uint8_t eixo = 0; eixo < 4; ++eixo) {
      const ServoCfg *c = &CONFIG_BRACOS[b][eixo];
      if (c->pino < 0 || !GPIO_IS_VALID_OUTPUT_GPIO(c->pino) || c->pino == PIN_RELE ||
          c->minimo < 0 || c->maximo > 180 || c->minimo > c->maximo ||
          c->inicial < c->minimo || c->inicial > c->maximo) done = false;
      for (uint8_t anterior = 0; anterior < b * 4 + eixo; ++anterior) {
        if (c->pino == CONFIG_BRACOS[anterior / 4][anterior % 4].pino) done = false;
      }
    }
  }
  if (!done) {
    ESP_LOGE(TAG, "Configuracao invalida: confira pinos exclusivos, limites e posicoes iniciais.");
    return ESP_FAIL;
  }

  for (uint8_t b = 0; b < BRACOS_ATIVOS; ++b) {
    for (uint8_t eixo = 0; eixo < 4; ++eixo) {
      const ServoCfg *c = &CONFIG_BRACOS[b][eixo];
      if (!servo_init(&servos[b][eixo], c->pino, (ledc_channel_t)(b * 4 + eixo), SERVO_MIN_US, SERVO_MAX_US)) done = false;
      // Sem sensor, a primeira referencia e o angulo inicial configurado.
      posicao[b][eixo] = c->inicial;
      servo_Set_Angle(&servos[b][eixo], c->inicial);
    }
  }
  if (!done) {
    ESP_LOGE(TAG, "Falha ao conectar servos; inicio bloqueado.");
    return ESP_FAIL;
  }
  ESP_LOGI(TAG, "Servos conectados nas posicoes iniciais.");

  return ESP_OK;
}

static void executarComandoJson(const ComandoJson *comando) {
  
  if (comando->braco >= BRACOS_ATIVOS) {
    registrar("Braco solicitado nao esta ativo.");
    return;
  }

  if (busy_control()) {
    registrar("Controle ocupado. Aguarde terminar ou envie parar.");
    return;
  }

  const uint8_t b = comando->braco;
  int alvo[4] = {posicao[b][0], posicao[b][1], posicao[b][2], posicao[b][3]};
  switch (comando->acao) {
    case JSON_EIXO: alvo[comando->eixo] = comando->angulo; break;
    case JSON_ABRIR_GARRA: alvo[3] = b == 0 ? ABERTA_1 : ABERTA_2; break;
    case JSON_FECHAR_GARRA: alvo[3] = b == 0 ? FECHADA_1 : FECHADA_2; break;
    case JSON_REPOUSO: {
      const Pose repouso = b == 0 ? (Pose){REPOUSO, ABERTA_1} : (Pose){REPOUSO_2, ABERTA_2};
      alvo[0] = repouso.base;
      alvo[1] = repouso.ombro;
      alvo[2] = repouso.cotovelo;
      alvo[3] = repouso.garra;
      break;
    }
    default: return;
  }
  for (uint8_t eixo = 0; eixo < 4; ++eixo) {
    const ServoCfg *c = &CONFIG_BRACOS[b][eixo];
    if (alvo[eixo] < c->minimo || alvo[eixo] > c->maximo) {
      registrar("Angulo fora dos limites configurados para o servo.");
      return;
    }
  }
  const Pose pose = {alvo[0], alvo[1], alvo[2], alvo[3]};
  mover(b, &pose);
  registrar("Comando JSON: movimento iniciado.");
}

static void iniciarCiclo(void) {
  if (busy_control()) {
    registrar("Controle ocupado. Aguarde terminar ou envie parar.");
    return;
  }
  pararEsteira();
  proximaEtapa = 0;
  espera = 0;
  inicio = tempoAtualMs();
  executando = true;
}

// Limite por periodo evita que uma rajada de comandos atrase o controle.
static void processarComandosJson(void) {
  ComandoJson comando;
  for (uint8_t n = 0; n < 8 && xQueueReceive(filaComandos, &comando, 0) == pdTRUE; ++n) {
    executarComandoJson(&comando);
  }
}

// Ocioso: dorme ate chegar um comando. Com movimento, ciclo ou esteira em
// andamento, acorda a cada periodo para animar servos e seguir as etapas.
static TickType_t wait_time(void) {
  return busy_control() || esteiraLigada ? ticks(PERIODO_CONTROLE_MS) : portMAX_DELAY;
}

static void taskControle() {

  bool estavaMovendo;
  bool comandoAvulsoConcluido;

  while(1) {
    uint32_t comandos = 0;
    xTaskNotifyWait(0, UINT32_MAX, &comandos, wait_time());

    // Se i e p chegarem no mesmo periodo, p prevalece.
    // Usasse o & sozinho para verificação bit a bit, para não da conflito com outros bits.
    if (comandos & CMD_PARAR) { 
      cancel_op("Cancelado. Reposicione bracos e cubo antes de reiniciar.");
    } else {

      if (comandos & CMD_INICIAR){
        iniciarCiclo();
      };
      
      if (comandos & CMD_JSON) {
        processarComandosJson();
      }
      
    }

    estavaMovendo = emMovimento;
    atualizarMovimento();
    
    comandoAvulsoConcluido = estavaMovendo && !emMovimento && !executando;
    if (comandoAvulsoConcluido) {
      registrar("Comando JSON: movimento concluido.");
    }

    atualizar();
  }
}

static bool ehComando(const char *texto, const char *curto, const char *longo) {
  return strcasecmp(texto, curto) == 0 || strcasecmp(texto, longo) == 0;
}

// Executado na tarefa do esp-mqtt: so traduz a mensagem e entrega ao controle.
static void aoReceberMqtt(const char *topico, int topico_len, const char *dados, int dados_len, void *ctx) {

  (void)ctx;

  if (topico_len != (int)strlen(TOPICO_COMANDO) || memcmp(topico, TOPICO_COMANDO, topico_len) != 0) return;
  if (dados_len <= 0 || dados_len > COMANDO_JSON_MAX) {
    registrar("Comando vazio ou maior que 256 bytes.");
    return;
  }
  char texto[COMANDO_JSON_MAX + 1];
  memcpy(texto, dados, dados_len);
  texto[dados_len] = '\0';

  if (ehComando(texto, "p", "parar")) {
    xTaskNotify(controleHandle, CMD_PARAR, eSetBits);
  } else if (ehComando(texto, "i", "iniciar")) {
    xTaskNotify(controleHandle, CMD_INICIAR, eSetBits);
  } else {
    ComandoJson comando;
    if (!comandoJsonParse(texto, dados_len, &comando)) {
      registrar("JSON invalido. Consulte docs/comandos-json.md.");
    } else if (comando.acao == JSON_PARAR) {
      xTaskNotify(controleHandle, CMD_PARAR, eSetBits);
    } else if (comando.acao == JSON_INICIAR) {
      xTaskNotify(controleHandle, CMD_INICIAR, eSetBits);
    } else if (xQueueSend(filaComandos, &comando, 0) != pdTRUE) {
      registrar("Fila de comandos cheia. Tente novamente.");
    } else {
      xTaskNotify(controleHandle, CMD_JSON, eSetBits);
    }
  }
}

// A cada (re)conexao a assinatura precisa ser refeita.
static void aoConectarMqtt(bool conectado, void *ctx) {
  (void)ctx;  
  if (conectado) mqtt_subscribe(TOPICO_COMANDO, 0);
}

// Serial e rede ficam fora do controle: imprimir e publicar podem bloquear.
static void taskLog(void *parameter) {
  (void)parameter;
  Mensagem m;
  for (;;) {
    if (xQueueReceive(filaMensagens, &m, portMAX_DELAY) != pdTRUE) continue;
    ESP_LOGI("task_log", "[%s] %s", m.topico, m.texto);
    const esp_err_t erro = mqtt_publish(m.topico, m.texto, m.qos, false);
    if (erro != ESP_OK && m.qos > 0) {
      ESP_LOGE("task_log", "Falha ao publicar \"%s\" em %s: %s", m.texto, m.topico, esp_err_to_name(erro));
    }
  }
}

void app_main(void) {

  esp_err_t ret; 

  // Primeiro: cria o loop de eventos usado pelo MQTT.
  ret = wifi_init_sta();
  if(ret != ESP_OK) {
    ESP_LOGE(TAG, "Falha na inicializacao do Wi-Fi. Reinicie a ESP32.");
    return;
  }

  ret = config_pins();
  if(ret != ESP_OK) {
    ESP_LOGE(TAG, "Falha na configuracao de pinos. Verifique os pinos e reinicie a ESP32.");
    return;
  }

  // Filas de mensagens e comandos. Tamanho definido para evitar bloqueio do controle.
  filaMensagens = xQueueCreate(24, sizeof(Mensagem));
  filaComandos = xQueueCreate(8, sizeof(ComandoJson));

  if (filaMensagens == NULL || filaComandos == NULL) {
    if (filaMensagens) vQueueDelete(filaMensagens);
    if (filaComandos) vQueueDelete(filaComandos);
    filaMensagens = filaComandos = NULL;
    pararEsteira();
    ESP_LOGE(TAG, "Falha ao criar fila RTOS. Reinicie a ESP32.");
    return;
  }

  if (xTaskCreate(taskControle, "Controle", 4096, NULL, 2, &controleHandle) != pdPASS) {
    vQueueDelete(filaMensagens);
    vQueueDelete(filaComandos);
    filaComandos = NULL;
    filaMensagens = NULL;
    pararEsteira();
    ESP_LOGE(TAG, "Falha ao criar tarefa de controle. Reinicie a ESP32.");
    return;
  }

  // Sem esta tarefa nenhuma mensagem e publicada; a fila cheia apenas descarta.
  if (xTaskCreate(taskLog, "Log", 4096, NULL, 1, NULL) != pdPASS) {
    ESP_LOGE(TAG, "Falha ao criar tarefa de log; log e comandos ao carrinho desativados.");
  }

  // MQTT conecta quando o Wi-Fi recebe IP. E a unica entrada de comandos.
  // Callbacks antes do init: o controle ja existe para receber os comandos.
  mqtt_callbacks(aoConectarMqtt, aoReceberMqtt, NULL);
  if (mqtt_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao iniciar MQTT; nenhum comando sera recebido.");
  }
}
