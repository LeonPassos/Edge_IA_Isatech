idf_component_register(
    SRCS
    "main.c"
    "enlace/enlace.c"
    "motor/motor.c"
    INCLUDE_DIRS "." "../../shared"
    PRIV_REQUIRES esp_driver_gpio esp_driver_ledc esp_timer esp_wifi esp_netif esp_event nvs_flash
)
