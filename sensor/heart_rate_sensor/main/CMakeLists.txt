idf_component_register(
    SRCS            "main.c"
    INCLUDE_DIRS    "."
    REQUIRES        driver esp_adc log nvs_flash max30102 as6221 esp_timer esp_wifi esp_http_server esp_http_client esp_netif
)
