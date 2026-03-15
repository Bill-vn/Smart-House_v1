idf_component_register(SRCS "main.c" "audio.c" "network.c" "cJSON.c" "execute_json.c" "mic.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_i2s esp_wifi esp_netif nvs_flash esp_http_client mbedtls driver esp_timer)