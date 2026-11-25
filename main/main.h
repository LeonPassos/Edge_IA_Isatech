#ifndef __MAIN_H__
#define __MAIN_H__

#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <stdatomic.h>
#include <assert.h>
#include <driver/gpio.h>
#include <esp_mac.h>
#include <esp_timer.h>
#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <esp_log.h>

#include "tipos.h"
#include "comandos/comando_json.h"

//MQTT
#include "mqtt/mqtt.h"
#include <mqtt_client.h>

//Wifi
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include "wifi/wifi.h"
#include "nvs_flash.h"

//Servo
#include <driver/ledc.h>
#include "servo/servo.h"

//JSON
#include <cJSON.h>

//Defines
#include "Defines.h"

#endif // __MAIN_H__
