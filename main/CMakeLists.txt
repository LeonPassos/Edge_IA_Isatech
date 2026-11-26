idf_component_register(
    SRCS
    "main.c"
    "botao/botao.c"
    "bracos/bracos.c"
    "carrinho/carrinho.c"
    "celula/celula.c"
    "comandos/comando_json.c"
    "esteira/esteira.c"
    "eventos/eventos.c"
    "fimcurso/fimcurso.c"
    "mqtt/mqtt.c"
    "posicoes/posicoes.c"
    "saida/saida.c"
    "sequencia/sequencia.c"
    "servo/servo.c"
    "supervisao/supervisao.c"
    "wifi/wifi.c"
    INCLUDE_DIRS "." "../shared"
    PRIV_REQUIRES esp_driver_gpio esp_driver_ledc
                  esp_timer esp_wifi esp_netif esp_event nvs_flash mqtt json
)
