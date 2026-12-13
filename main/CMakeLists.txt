idf_component_register(
    SRCS "main.cpp" "swarm.cpp" "network.cpp" "mqtt_test.cpp"
    PRIV_REQUIRES esp_hw_support esp_system esp_timer esp_driver_gpio esp_driver_spi
                  esp_event esp_netif esp_wifi lwip mbedtls nvs_flash
)
