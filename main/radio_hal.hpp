#pragma once

#include "Hal.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

class RadioHal final : public RadioLibHal {
public:
    RadioHal() : RadioLibHal(GPIO_MODE_INPUT, GPIO_MODE_OUTPUT, 0, 1,
                             GPIO_INTR_POSEDGE, GPIO_INTR_NEGEDGE) {}

    void init() override { spiBegin(); }
    void term() override { spiEnd(); }

    void pinMode(uint32_t pin, uint32_t mode) override
    {
        if (pin != RADIOLIB_NC) {
            gpio_set_direction(static_cast<gpio_num_t>(pin), static_cast<gpio_mode_t>(mode));
        }
    }

    void digitalWrite(uint32_t pin, uint32_t value) override
    {
        if (pin != RADIOLIB_NC) {
            gpio_set_level(static_cast<gpio_num_t>(pin), value);
        }
    }

    uint32_t digitalRead(uint32_t pin) override
    {
        return pin == RADIOLIB_NC ? 0 : gpio_get_level(static_cast<gpio_num_t>(pin));
    }

    // The SX1276 driver polls DIO0 in the radio task.
    void attachInterrupt(uint32_t, void (*)(), uint32_t) override {}
    void detachInterrupt(uint32_t) override {}

    void delay(RadioLibTime_t ms) override
    {
        if (ms > 0) {
            vTaskDelay(pdMS_TO_TICKS(ms) + 1);
        }
    }

    void delayMicroseconds(RadioLibTime_t us) override { esp_rom_delay_us(us); }
    RadioLibTime_t micros() override { return esp_timer_get_time(); }
    RadioLibTime_t millis() override { return esp_timer_get_time() / 1000; }
    long pulseIn(uint32_t, uint32_t, RadioLibTime_t) override { return 0; }
    void yield() override { vTaskDelay(1); }

    void spiBegin() override
    {
        spi_bus_config_t bus{};
        bus.mosi_io_num = 27;
        bus.miso_io_num = 19;
        bus.sclk_io_num = 5;
        bus.quadwp_io_num = -1;
        bus.quadhd_io_num = -1;
        bus.data4_io_num = -1;
        bus.data5_io_num = -1;
        bus.data6_io_num = -1;
        bus.data7_io_num = -1;
        bus.max_transfer_sz = 256;
        ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED));

        spi_device_interface_config_t config{};
        config.clock_speed_hz = 2000000;
        config.spics_io_num = -1;
        config.queue_size = 1;
        ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &config, &device_));
    }

    void spiBeginTransaction() override {}
    void spiEndTransaction() override {}

    void spiTransfer(uint8_t *out, size_t length, uint8_t *in) override
    {
        spi_transaction_t transaction{};
        transaction.length = length * 8;
        transaction.tx_buffer = out;
        transaction.rx_buffer = in;
        ESP_ERROR_CHECK(spi_device_polling_transmit(device_, &transaction));
    }

    void spiEnd() override
    {
        if (device_ != nullptr) {
            spi_bus_remove_device(device_);
            spi_bus_free(SPI2_HOST);
            device_ = nullptr;
        }
    }

private:
    spi_device_handle_t device_ = nullptr;
};
