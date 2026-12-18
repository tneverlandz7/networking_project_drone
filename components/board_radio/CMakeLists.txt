# 仅封装已有 Week 6 板级驱动。应用层发包策略与接收判定由学生完成。
idf_component_register(SRCS "lora_transport.cpp" INCLUDE_DIRS "include"
    PRIV_REQUIRES radiolib esp_driver_spi esp_driver_gpio esp_timer esp_hw_support)
