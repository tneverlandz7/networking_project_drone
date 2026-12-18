idf_component_register(SRCS "time_sync.c" "wifi_psk.c" INCLUDE_DIRS "."
    PRIV_REQUIRES esp_wifi esp_netif esp_event nvs_flash lwip)
