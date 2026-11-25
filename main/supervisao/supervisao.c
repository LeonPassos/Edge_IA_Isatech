#include "supervisao/supervisao.h"
#include "eventos/eventos.h"
#include "saida/saida.h"

static bool ehComando(const char *texto, const char *curto, const char *longo) {
  return strcasecmp(texto, curto) == 0 || strcasecmp(texto, longo) == 0;
}

static void enviar(TipoEvento tipo) {
  const Evento e = {.tipo = tipo};
  // Abortar passa na frente de eventos pendentes.
  const bool enviado = tipo == EVT_ABORTAR ? eventos_enviar_urgente(&e) : eventos_enviar(&e, 0);
  if (!enviado) saida_log("Fila de eventos cheia. Tente novamente.");
}

static void enviarManual(const ComandoJson *comando) {
  const Evento e = {.tipo = EVT_COMANDO_MANUAL, .manual = *comando};
  if (!eventos_enviar(&e, 0)) saida_log("Fila de eventos cheia. Tente novamente.");
}

// Executado na tarefa do esp-mqtt: so traduz a mensagem e entrega a celula.
static void aoReceberMqtt(const char *topico, int topico_len, const char *dados, int dados_len, void *ctx) {
  (void)ctx;
  if (topico_len != (int)strlen(TOPICO_COMANDO) || memcmp(topico, TOPICO_COMANDO, topico_len) != 0) return;
  if (dados_len <= 0 || dados_len > COMANDO_JSON_MAX) {
    saida_log("Comando vazio ou maior que 256 bytes.");
    return;
  }
  char texto[COMANDO_JSON_MAX + 1];
  memcpy(texto, dados, dados_len);
  texto[dados_len] = '\0';

  if (ehComando(texto, "p", "parar")) {
    enviar(EVT_ABORTAR);
  } else if (ehComando(texto, "c", "cancelar")) {
    enviar(EVT_CANCELAR);
  } else if (ehComando(texto, "i", "iniciar")) {
    enviar(EVT_INICIAR_LOOP);
  } else if (strcasecmp(texto, "ciclo") == 0) {
    enviar(EVT_CICLO_UNICO);
  } else {
    ComandoJson comando;
    if (!comandoJsonParse(texto, dados_len, &comando)) {
      saida_log("JSON invalido. Consulte docs/comandos-json.md.");
      return;
    }
    switch (comando.acao) {
      case JSON_PARAR:    enviar(EVT_ABORTAR); break;
      case JSON_CANCELAR: enviar(EVT_CANCELAR); break;
      case JSON_INICIAR:  enviar(EVT_INICIAR_LOOP); break;
      case JSON_CICLO:    enviar(EVT_CICLO_UNICO); break;
      default:            enviarManual(&comando); break;
    }
  }
}

// A cada (re)conexao a assinatura precisa ser refeita.
static void aoConectarMqtt(bool conectado, void *ctx) {
  (void)ctx;
  if (conectado) mqtt_subscribe(TOPICO_COMANDO, 0);
}

esp_err_t supervisao_init(void) {
  // Callbacks antes do init: a celula ja existe para receber os eventos.
  mqtt_callbacks(aoConectarMqtt, aoReceberMqtt, NULL);
  return mqtt_init();
}
