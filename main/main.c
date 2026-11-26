#include "main.h"
#include "botao/botao.h"
#include "bracos/bracos.h"
#include "carrinho/carrinho.h"
#include "celula/celula.h"
#include "esteira/esteira.h"
#include "eventos/eventos.h"
#include "posicoes/posicoes.h"
#include "saida/saida.h"
#include "sequencia/sequencia.h"
#include "supervisao/supervisao.h"

static const char *TAG = "main";

// Tarefas (nucleo 1, exceto saida e MQTT):
//   Carrinho (6) fins de curso a cada 5 ms e enlace ESP-NOW com o carrinho
//   Bracos (5)  interpola os servos a cada 20 ms durante um movimento
//   Celula (4)  maquina de estados; dorme ate chegar um evento
//   Botao  (3)  le o botao a cada 10 ms
//   Saida  (1)  log serial e publicacoes MQTT
void app_main(void) {
  // Primeiro o rele: a esteira fica desligada desde o boot.
  if (esteira_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao configurar o rele da esteira. Reinicie a ESP32.");
    return;
  }

  // Cria o loop de eventos padrao usado pelo MQTT.
  if (wifi_init_sta() != ESP_OK) {
    ESP_LOGE(TAG, "Falha na inicializacao do Wi-Fi. Reinicie a ESP32.");
    return;
  }

  if (saida_init() != ESP_OK || eventos_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao criar filas RTOS. Reinicie a ESP32.");
    return;
  }

  // NVS ja iniciada por wifi_init_sta(); as poses sao usadas pelos bracos.
  if (posicoes_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao carregar as poses. Reinicie a ESP32.");
    return;
  }

  // Depois das poses: as etapas sao validadas contra elas.
  if (sequencia_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao carregar a sequencia. Reinicie a ESP32.");
    return;
  }

  if (bracos_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha nos servos. Verifique os pinos e reinicie a ESP32.");
    return;
  }

  if (celula_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao criar a maquina de estados. Reinicie a ESP32.");
    return;
  }

  // Sem carrinho os bracos ainda funcionam: so registra a falha.
  if (carrinho_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao iniciar o carrinho (ESP-NOW ou fins de curso).");
  }

  // Botao e MQTT sao entradas independentes: a falha de um nao bloqueia o outro.
  if (botao_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao iniciar o botao; use os comandos MQTT.");
  }
  if (supervisao_init() != ESP_OK) {
    ESP_LOGE(TAG, "Falha ao iniciar MQTT; use o botao.");
  }

  saida_log("Celula pronta. 1 toque inicia o loop.");
}
