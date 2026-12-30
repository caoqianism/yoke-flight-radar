idf_component_register(
    SRCS "main.c" "flight.c" "display.c" "view.c"
    INCLUDE_DIRS "."
    REQUIRES esp_lcd driver nvs_flash esp_wifi esp_event esp_netif esp_http_client mbedtls json lwip esp_timer
)
set_source_files_properties("display.c" PROPERTIES COMPILE_OPTIONS "-O3")
