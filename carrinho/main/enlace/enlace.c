#include "enlace/enlace.h"
#include <string.h>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <nvs_flash.h>

static const char *TAG = "enlace";

static const uint8_t BROADCAST[MAC_TAMANHO] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

static QueueHandle_t destino = NULL;
static uint8_t macCelula[MAC_TAMANHO];
static bool temCelula = false;

static esp_err_t adicionarPeer(const uint8_t mac[MAC_TAMANHO]) {
  esp_now_peer_info_t peer = {
    .channel = 0,  // acompanha o canal atual
    .ifidx = WIFI_IF_STA,
    .encrypt = false,
  };
  memcpy(peer.peer_addr, mac, MAC_TAMANHO);
  return esp_now_add_peer(&peer);
}

// Executado na tarefa do Wi-Fi: so valida e repassa.
static void aoReceber(const esp_now_recv_info_t *info, const uint8_t *dados, int tamanho) {
  if (tamanho != sizeof(MsgCarrinho)) return;
  Recebida r;
  memcpy(&r.msg, dados, sizeof(MsgCarrinho));
  if (r.msg.rede != CARRINHO_REDE || r.msg.versao != CARRINHO_VERSAO) return;
  if (r.msg.tipo != MSG_PRESENTE && r.msg.tipo != MSG_MOVER && r.msg.tipo != MSG_PARAR) return;
  memcpy(r.mac, info->src_addr, MAC_TAMANHO);
  xQueueSend(destino, &r, 0);  // fila cheia: a celula reenvia
}

esp_err_t enlace_init(QueueHandle_t fila) {
  destino = fila;
  esp_err_t erro = nvs_flash_init();
  if (erro == ESP_ERR_NVS_NO_FREE_PAGES || erro == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    erro = nvs_flash_init();
  }
  if (erro != ESP_OK) return erro;
  if ((erro = esp_netif_init()) != ESP_OK) return erro;
  if ((erro = esp_event_loop_create_default()) != ESP_OK) return erro;

  const wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  if ((erro = esp_wifi_init(&cfg)) != ESP_OK) return erro;
  if ((erro = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK) return erro;
  if ((erro = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return erro;
  if ((erro = esp_wifi_start()) != ESP_OK) return erro;

  if ((erro = esp_now_init()) != ESP_OK) return erro;
  if ((erro = esp_now_register_recv_cb(aoReceber)) != ESP_OK) return erro;
  return adicionarPeer(BROADCAST);
}

void enlace_procurar(uint8_t canal) {
  esp_wifi_set_channel(canal, WIFI_SECOND_CHAN_NONE);
  const MsgCarrinho m = {
    .rede = CARRINHO_REDE,
    .versao = CARRINHO_VERSAO,
    .tipo = MSG_PROCURA,
  };
  esp_now_send(BROADCAST, (const uint8_t *)&m, sizeof(m));
}

esp_err_t enlace_registrar_celula(const uint8_t mac[MAC_TAMANHO]) {
  if (temCelula && memcmp(mac, macCelula, MAC_TAMANHO) == 0) return ESP_OK;
  if (temCelula) esp_now_del_peer(macCelula);
  temCelula = false;
  const esp_err_t erro = adicionarPeer(mac);
  if (erro != ESP_OK) {
    ESP_LOGE(TAG, "esp_now_add_peer: %s", esp_err_to_name(erro));
    return erro;
  }
  memcpy(macCelula, mac, MAC_TAMANHO);
  temCelula = true;
  return ESP_OK;
}

void enlace_enviar(const MsgCarrinho *msg) {
  if (!temCelula) return;
  const esp_err_t erro = esp_now_send(macCelula, (const uint8_t *)msg, sizeof(*msg));
  if (erro != ESP_OK) ESP_LOGW(TAG, "esp_now_send: %s", esp_err_to_name(erro));
}
