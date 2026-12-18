#include "lora_transport.h"

#include <algorithm>
#include <cstring>

#include <RadioLib.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

// LILYGO LoRa32 V1.6.1 schematic, SX1276/RFM95 radio connection.
constexpr gpio_num_t kSck = GPIO_NUM_5;
constexpr gpio_num_t kMiso = GPIO_NUM_19;
constexpr gpio_num_t kMosi = GPIO_NUM_27;
constexpr gpio_num_t kNss = GPIO_NUM_18;
constexpr gpio_num_t kReset = GPIO_NUM_23;
constexpr gpio_num_t kDio0 = GPIO_NUM_26;
constexpr gpio_num_t kDio1 = GPIO_NUM_33;
constexpr spi_host_device_t kSpiBus = SPI2_HOST;
constexpr size_t kSpiChunk = 64;
constexpr size_t kMaxFrame = RADIOLIB_SX127X_MAX_PACKET_LENGTH;
constexpr char kTag[] = "lab6_lora";

// Use the ESP-IDF driver instead of directly programming the SPI peripheral.
// RadioLib controls NSS, so a FIFO transfer may span several driver chunks.
class LabRadioHal final : public RadioLibHal {
public:
    LabRadioHal() : RadioLibHal(GPIO_MODE_INPUT, GPIO_MODE_OUTPUT, 0, 1,
                                GPIO_INTR_POSEDGE, GPIO_INTR_NEGEDGE) {}

    void init() override { spiBegin(); }
    void term() override { spiEnd(); }

    void pinMode(uint32_t pin, uint32_t mode) override
    {
        if (pin != RADIOLIB_NC) {
            remember(gpio_set_direction(static_cast<gpio_num_t>(pin), static_cast<gpio_mode_t>(mode)));
        }
    }

    void digitalWrite(uint32_t pin, uint32_t level) override
    {
        if (pin != RADIOLIB_NC) {
            remember(gpio_set_level(static_cast<gpio_num_t>(pin), level));
        }
    }

    uint32_t digitalRead(uint32_t pin) override
    {
        return pin == RADIOLIB_NC ? 0 : gpio_get_level(static_cast<gpio_num_t>(pin));
    }

    // The transport polls the DIO0 level. RadioLib's callback and pulse APIs
    // are only required for other protocols, not the SX1276 LoRa calls here.
    void attachInterrupt(uint32_t, void (*)(void), uint32_t) override {}
    void detachInterrupt(uint32_t) override {}
    long pulseIn(uint32_t, uint32_t, RadioLibTime_t) override { return 0; }

    void delay(RadioLibTime_t ms) override
    {
        if (ms != 0) {
            vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(ms)));
        }
    }

    void delayMicroseconds(RadioLibTime_t us) override { esp_rom_delay_us(us); }
    RadioLibTime_t millis() override { return static_cast<RadioLibTime_t>(esp_timer_get_time() / 1000); }
    RadioLibTime_t micros() override { return static_cast<RadioLibTime_t>(esp_timer_get_time()); }
    void yield() override { vTaskDelay(1); }

    void spiBegin() override
    {
        spi_bus_config_t bus = {};
        bus.mosi_io_num = kMosi;
        bus.miso_io_num = kMiso;
        bus.sclk_io_num = kSck;
        bus.quadwp_io_num = -1;
        bus.quadhd_io_num = -1;
        bus.data4_io_num = -1;
        bus.data5_io_num = -1;
        bus.data6_io_num = -1;
        bus.data7_io_num = -1;
        bus.max_transfer_sz = kSpiChunk;
        const esp_err_t bus_error = spi_bus_initialize(kSpiBus, &bus, SPI_DMA_DISABLED);
        remember(bus_error);
        if (bus_error != ESP_OK) {
            return;
        }
        owns_bus_ = true;

        spi_device_interface_config_t device = {};
        device.clock_speed_hz = 2000000;
        device.mode = 0;
        device.spics_io_num = -1;
        device.queue_size = 1;
        remember(spi_bus_add_device(kSpiBus, &device, &device_));
    }

    void spiBeginTransaction() override {}
    void spiEndTransaction() override {}

    void spiTransfer(uint8_t *out, size_t length, uint8_t *in) override
    {
        for (size_t offset = 0; offset < length;) {
            if (device_ == nullptr || error_ != ESP_OK) {
                remember(ESP_ERR_INVALID_STATE);
                if (in != nullptr) {
                    std::memset(in + offset, 0, length - offset);
                }
                return;
            }
            const size_t chunk = std::min(kSpiChunk, length - offset);
            spi_transaction_t transaction = {};
            transaction.length = 8 * chunk;
            transaction.tx_buffer = out == nullptr ? nullptr : out + offset;
            transaction.rx_buffer = in == nullptr ? nullptr : in + offset;
            const esp_err_t result = spi_device_polling_transmit(device_, &transaction);
            remember(result);
            if (result != ESP_OK) {
                if (in != nullptr) {
                    std::memset(in + offset, 0, length - offset);
                }
                return;
            }
            offset += chunk;
        }
    }

    void spiEnd() override
    {
        if (device_ != nullptr) {
            remember(spi_bus_remove_device(device_));
            device_ = nullptr;
        }
        if (owns_bus_) {
            remember(spi_bus_free(kSpiBus));
            owns_bus_ = false;
        }
    }

    esp_err_t takeError()
    {
        const esp_err_t error = error_;
        error_ = ESP_OK;
        return error;
    }

private:
    void remember(esp_err_t error)
    {
        if (error_ == ESP_OK) {
            error_ = error;
        }
    }

    spi_device_handle_t device_ = nullptr;
    bool owns_bus_ = false;
    esp_err_t error_ = ESP_OK;
};

LabRadioHal hal;
Module module(&hal, kNss, kDio0, kReset, kDio1);
SX1276 radio(&module);
bool ready = false;

esp_err_t radio_status(int16_t status)
{
    const esp_err_t hal_error = hal.takeError();
    if (hal_error != ESP_OK) {
        ESP_LOGE(kTag, "Radio I/O failed: %s", esp_err_to_name(hal_error));
        return hal_error;
    }
    switch (status) {
    case RADIOLIB_ERR_NONE:
        return ESP_OK;
    case RADIOLIB_ERR_CHIP_NOT_FOUND:
        return ESP_ERR_NOT_FOUND;
    case RADIOLIB_ERR_PACKET_TOO_LONG:
        return ESP_ERR_INVALID_SIZE;
    case RADIOLIB_ERR_RX_TIMEOUT:
    case RADIOLIB_ERR_TX_TIMEOUT:
        return ESP_ERR_TIMEOUT;
    case RADIOLIB_ERR_CRC_MISMATCH:
    case RADIOLIB_ERR_LORA_HEADER_DAMAGED:
        return ESP_ERR_INVALID_CRC;
    case RADIOLIB_ERR_INVALID_BANDWIDTH:
    case RADIOLIB_ERR_INVALID_SPREADING_FACTOR:
    case RADIOLIB_ERR_INVALID_CODING_RATE:
    case RADIOLIB_ERR_INVALID_FREQUENCY:
    case RADIOLIB_ERR_INVALID_OUTPUT_POWER:
    case RADIOLIB_ERR_INVALID_PREAMBLE_LENGTH:
        ESP_LOGE(kTag, "Invalid radio configuration: RadioLib error %d", status);
        return ESP_ERR_INVALID_ARG;
    default:
        ESP_LOGE(kTag, "RadioLib error %d", status);
        return ESP_FAIL;
    }
}

bool wait_for_dio0(uint32_t timeout_ms)
{
    const int64_t deadline = esp_timer_get_time() + 1000LL * timeout_ms;
    do {
        if (gpio_get_level(kDio0) != 0) {
            return true;
        }
        if (esp_timer_get_time() >= deadline) {
            return false;
        }
        vTaskDelay(1);
    } while (true);
}

esp_err_t rearm_receive()
{
    const esp_err_t err = radio_status(radio.startReceive());
    ready = err == ESP_OK;
    return err;
}

}  // namespace

esp_err_t lora_transport_init(const lora_config_t *config)
{
    if (config == nullptr || config->spreading_factor < 7 || config->spreading_factor > 12 ||
        config->coding_rate_denominator < 5 || config->coding_rate_denominator > 8) {
        return ESP_ERR_INVALID_ARG;
    }
    if (ready) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t status = radio_status(radio.begin(config->frequency_hz / 1000000.0f,
                                                 config->bandwidth_hz / 1000.0f,
                                                 config->spreading_factor,
                                                 config->coding_rate_denominator,
                                                 config->sync_word, config->tx_power_dbm,
                                                 config->preamble_symbols));
    if (status == ESP_OK) {
        status = radio_status(radio.explicitHeader());
    }
    if (status == ESP_OK) {
        status = radio_status(radio.setCRC(true));
    }
    if (status == ESP_OK) {
        status = radio_status(radio.invertIQ(false));
    }
    if (status == ESP_OK) {
        status = rearm_receive();
    }
    if (status != ESP_OK) {
        hal.term();
        hal.takeError();
    }
    return status;
}

esp_err_t lora_transport_receive(uint8_t *frame, size_t capacity, size_t *length,
                                 int16_t *rssi_dbm, uint32_t timeout_ms)
{
    if (frame == nullptr || length == nullptr || capacity == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    *length = 0;
    if (!ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!wait_for_dio0(timeout_ms)) {
        return ESP_ERR_TIMEOUT;
    }

    const size_t wire_length = radio.getPacketLength();
    // readData caps the copy at capacity, drains any excess and clears RxDone.
    const esp_err_t status = radio_status(radio.readData(frame, capacity));
    if (status != ESP_OK) {
        return status;
    }
    if (wire_length == 0 || wire_length > capacity) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (rssi_dbm != nullptr) {
        *rssi_dbm = static_cast<int16_t>(radio.getRSSI());
        const esp_err_t rssi_status = radio_status(RADIOLIB_ERR_NONE);
        if (rssi_status != ESP_OK) {
            return rssi_status;
        }
    }
    *length = wire_length;
    return ESP_OK;
}

esp_err_t lora_transport_send(const uint8_t *frame, size_t length, uint32_t timeout_ms)
{
    if (frame == nullptr || length == 0 || length > kMaxFrame || timeout_ms == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!ready) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t status = radio_status(radio.startTransmit(frame, length));
    if (status == ESP_OK && !wait_for_dio0(timeout_ms)) {
        status = ESP_ERR_TIMEOUT;
    }
    const esp_err_t finish_status = radio_status(radio.finishTransmit());
    const esp_err_t receive_status = rearm_receive();
    if (status != ESP_OK) {
        return status;
    }
    return finish_status != ESP_OK ? finish_status : receive_status;
}

uint32_t lora_transport_airtime_us(size_t length)
{
    if (!ready || length == 0 || length > kMaxFrame) {
        return 0;
    }
    const RadioLibTime_t airtime = radio.getTimeOnAir(length);
    return radio_status(RADIOLIB_ERR_NONE) == ESP_OK ? static_cast<uint32_t>(airtime) : 0;
}
