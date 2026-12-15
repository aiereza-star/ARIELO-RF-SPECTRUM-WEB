idf_component_register(
    SRCS "web_espectro.c" "main.c" "spectrum_rx.c" "wifi_prueba.c" "config_gestor.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_i2c esp_driver_gpio

    PRIV_REQUIRES esp_http_server esp_timer esp_event esp_netif esp_wifi nvs_flash
)
