#include "sdkconfig.h"

#if CONFIG_SWARM_SELF_TEST
#include <array>
#include <cstring>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "network.hpp"

namespace {

constexpr char topic[] = "COMP0221/swarm/0/state";
constexpr uint16_t port = 18883;
const char *const tag = "mqtt_test";

int read_message(int fd, uint8_t &header, std::array<char, 512> &body)
{
    if (recv(fd, &header, 1, MSG_WAITALL) != 1) {
        return -1;
    }
    size_t length = 0;
    for (size_t multiplier = 1; multiplier <= 128; multiplier *= 128) {
        uint8_t byte;
        if (recv(fd, &byte, 1, MSG_WAITALL) != 1) {
            return -1;
        }
        length += (byte & 0x7f) * multiplier;
        if ((byte & 0x80) == 0) {
            if (length > body.size() ||
                (length != 0 && recv(fd, body.data(), length, MSG_WAITALL) != static_cast<int>(length))) {
                return -1;
            }
            return length;
        }
    }
    return -1;
}

void broker_task(void *arg)
{
    const int listener = static_cast<int>(reinterpret_cast<intptr_t>(arg));
    unsigned count = 0;
    for (;;) {
        const int fd = accept(listener, nullptr, nullptr);
        if (fd < 0) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        std::array<char, 512> body{};
        uint8_t header;
        const int size = read_message(fd, header, body);
        const uint8_t connack[] = {0x20, 0x02, 0x00, 0x00};
        if (size >= 7 && header == 0x10 && std::memcmp(body.data() + 2, "MQTT", 4) == 0 &&
            body[6] == 4 && send(fd, connack, sizeof(connack), 0) == sizeof(connack)) {
            for (;;) {
                const int length = read_message(fd, header, body);
                if (length < 0 || header == 0xe0) {
                    break;
                }
                if (header == 0xc0) {
                    const uint8_t pong[] = {0xd0, 0x00};
                    send(fd, pong, sizeof(pong), 0);
                }
                constexpr int topic_size = sizeof(topic) - 1;
                constexpr int payload_offset = topic_size + 2;
                if (header == 0x30 && length > payload_offset &&
                    body[0] == 0 && body[1] == topic_size &&
                    std::memcmp(body.data() + 2, topic, topic_size) == 0) {
                    ++count;
                    if (count <= 2 || count % 10 == 0) {
                        ESP_LOGI(tag, "BROKER_RX count=%u topic=%s payload=%.*s", count, topic,
                                 length - payload_offset, body.data() + payload_offset);
                    }
                }
            }
        }
        close(fd);
    }
}

} // namespace

bool start_mqtt_test_broker()
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    const int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (listener < 0 || bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0 ||
        listen(listener, 1) < 0 ||
        xTaskCreate(broker_task, "mqtt_fixture", 4096,
                    reinterpret_cast<void *>(static_cast<intptr_t>(listener)), 2, nullptr) != pdPASS) {
        if (listener >= 0) {
            close(listener);
        }
        ESP_LOGE(tag, "Loopback MQTT fixture failed");
        return false;
    }
    return start_mqtt("mqtt://127.0.0.1:18883");
}
#endif
