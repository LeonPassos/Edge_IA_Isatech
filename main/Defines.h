#ifndef DEFINES_H
#define DEFINES_H

// Wi-Fi: ESP_WIFI_SSID e ESP_WIFI_PASS ficam em credenciais.h (fora do git).
#include "credenciais.h"

// Topicos da aplicacao. O estado online/offline fica em MQTT_TOPICO_ESTADO.
#define TOPICO_COMANDO      "isatech/comando" // i/iniciar, p/parar ou JSON
#define TOPICO_LOG          "isatech/log"     // mensagens do ciclo
#define TOPICO_CARRINHO     "isatech/carrinho" // "Iniciar" ao fim da esteira, "Finalizar" ao fim do ciclo
#define MQTT_TOPICO_ESTADO  "isatech/status" //online ou offline

#define SERVO_MIN_US 500
#define SERVO_MAX_US 2500

#define PIN_RELE GPIO_NUM_33

// Botao entre o GPIO e o GND (pull-up interno).
#define PIN_BOTAO GPIO_NUM_32
#define BOTAO_PERIODO_MS   10    // leitura
#define BOTAO_DEBOUNCE_MS  30    // nivel estavel para aceitar a mudanca
#define BOTAO_DUPLO_MS     400   // janela para o segundo toque
#define BOTAO_LONGO_MS     2000  // segurar para abortar

#define ATUALIZACAO_SERVO_MS 20
#define VELOCIDADE_GRAUS_S 75.0f
#define VELOCIDADE_FECHAR_GARRA_2_GRAUS_S 20.0f
// Rele ativo em nivel baixo: IN em GND liga; IN em nivel alto desliga.
#define RELE_LIGADO 0
#define RELE_DESLIGADO 1
#define MOVIMENTO_MS 1500
#define GARRA_MS 2500
#define ESTEIRA_MS 6000 // Esteira funciona por tempo fixo.
#define ACOMODAR_MS 700

// Os angulos das poses ficam na NVS e sao alterados em tempo de execucao
// (set_position). Valores de fabrica: tabela em main/posicoes/posicoes.c.


#endif // DEFINES_H
