#include "network.hpp"

#include <atomic>
#include <cstring>

#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "mqtt_client.h"
#include "sdkconfig.h"

namespace {

const char *const tag = "network";
constexpr char topic[] = "COMP0221/swarm/0/state";
esp_mqtt_client_handle_t client = nullptr;
std::atomic<bool> connected{false};
std::atomic<bool> synced{false};
bool sntp_started = false;

void time_ready(timeval *)
{
    if (!synced.exchange(true)) {
        ESP_LOGI(tag, "NTP_SYNC");
    }
}

void on_ip(void *, esp_event_base_t, int32_t, void *)
{
    if (!sntp_started) {
        const auto status = esp_netif_sntp_start();
        sntp_started = status == ESP_OK;
        if (!sntp_started) {
            ESP_LOGW(tag, "NTP start failed: %s", esp_err_to_name(status));
        }
    }
}

void on_wifi(void *, esp_event_base_t, int32_t event, void *)
{
    if (event == WIFI_EVENT_STA_START || event == WIFI_EVENT_STA_DISCONNECTED) {
        if (event == WIFI_EVENT_STA_DISCONNECTED) {
            connected = false;
        }
        esp_wifi_connect();
    }
}

void on_mqtt(void *, esp_event_base_t, int32_t event, void *)
{
    switch (event) {
    case MQTT_EVENT_CONNECTED:
        connected = true;
        ESP_LOGI(tag, "MQTT_CONNECTED topic=%s", topic);
        break;
    case MQTT_EVENT_DISCONNECTED:
    case MQTT_EVENT_ERROR:
        connected = false;
        ESP_LOGW(tag, "MQTT_NOT_CONNECTED event=%ld", static_cast<long>(event));
        break;
    default:
        break;
    }
}

} // namespace

bool start_network(const char *ssid, const char *passphrase, const char *broker_uri,
                   const char *ntp_server)
{
    wifi_config_t wifi{};
    const size_t ssid_size = std::strlen(ssid);
    const size_t password_size = std::strlen(passphrase);
    if (ssid_size == 0 || ssid_size > sizeof(wifi.sta.ssid) ||
        password_size > sizeof(wifi.sta.password) || ntp_server[0] == '\0' ||
        (std::strncmp(broker_uri, "mqtt://", 7) != 0 && std::strncmp(broker_uri, "mqtts://", 8) != 0)) {
        ESP_LOGE(tag, "Configure Wi-Fi, NTP server and MQTT URI in menuconfig");
        return false;
    }
    std::memcpy(wifi.sta.ssid, ssid, ssid_size);
    std::memcpy(wifi.sta.password, passphrase, password_size);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    if (esp_netif_create_default_wifi_sta() == nullptr) {
        ESP_LOGE(tag, "Wi-Fi interface unavailable");
        return false;
    }
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(ntp_server);
    sntp.start = false;
    sntp.sync_cb = time_ready;
    ESP_ERROR_CHECK(esp_netif_sntp_init(&sntp));

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, nullptr));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi));
    ESP_ERROR_CHECK(esp_wifi_start());
    return start_mqtt(broker_uri);
}

bool start_mqtt(const char *broker_uri)
{
    esp_mqtt_client_config_t mqtt{};
    mqtt.broker.address.uri = broker_uri;
    mqtt.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
    mqtt.network.timeout_ms = 1000;
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
    mqtt.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
#endif
    client = esp_mqtt_client_init(&mqtt);
    if (client == nullptr) {
        ESP_LOGE(tag, "MQTT client unavailable");
        return false;
    }
    ESP_ERROR_CHECK(esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, on_mqtt, nullptr));
    ESP_ERROR_CHECK(esp_mqtt_client_start(client));
    return true;
}

bool clock_is_synced() { return synced.load(); }
bool mqtt_ready() { return connected.load(); }

bool publish_telemetry(const char *payload, int length)
{
    return connected && esp_mqtt_client_publish(client, topic, payload, length, 0, 0) >= 0;
}
