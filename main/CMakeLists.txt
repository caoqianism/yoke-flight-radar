idf_component_register(
    SRCS "main.c" "flight.c" "display.c"
    INCLUDE_DIRS "."
    REQUIRES esp_lcd driver nvs_flash esp_wifi esp_event esp_netif esp_http_client json lwip esp_timer
)
