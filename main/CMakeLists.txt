include($ENV{IDF_PATH}/tools/cmake/version.cmake)
if(IDF_VERSION_MAJOR LESS 6)
    set(cw_mqtt_component mqtt)
endif()
idf_component_register(SRCS "main.c" "flight.c" "protocol.c" "neighbors.c"
                        "radio_task.c" "telemetry.c"
    PRIV_REQUIRES board_radio lab_net esp_timer esp_hw_support esp_event esp_netif esp_wifi
                  nvs_flash ${cw_mqtt_component} mbedtls lwip)
