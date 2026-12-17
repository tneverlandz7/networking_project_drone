#include "swarm.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <inttypes.h>
#include <sys/time.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "psa/crypto.h"
#include "modules/SX127x/SX1276.h"
#include "sdkconfig.h"

#include "network.hpp"
#include "radio_hal.hpp"

#if CONFIG_SWARM_SELF_TEST
bool start_mqtt_test_broker();
#endif

namespace {

using namespace swarm;

const char *const tag = "cw1";
constexpr unsigned physics_ms = 20;
constexpr unsigned control_ms = 100;
constexpr unsigned telemetry_ms = 500;
constexpr uint8_t team = CONFIG_SWARM_TEAM_ID;
constexpr uint64_t fixture_epoch = 1760000000000ULL;
constexpr NodeId fixture_self{2, 0, 0, 0, 0, 3};
constexpr NodeId fixture_a{2, 0, 0, 0, 0, 1};
constexpr NodeId fixture_b{2, 0, 0, 0, 0, 2};
constexpr int irq_pin = 26;
constexpr uint32_t sequence_block = 32;
constexpr uint32_t age_limit_ms = 15000;

struct Timing {
    int64_t min_us = INT64_MAX;
    int64_t max_us = 0;
    int64_t sum_us = 0;
};

QueueHandle_t state_queue;
QueueHandle_t command_queue;
QueueHandle_t neighbor_queue;
QueueHandle_t timing_queue;
NodeId self;
mbedtls_svc_key_id_t auth_key{};

uint64_t uptime_ms() { return esp_timer_get_time() / 1000; }

uint64_t local_time_ms()
{
#if CONFIG_SWARM_SELF_TEST
    return fixture_epoch + uptime_ms();
#else
    timeval now{};
    gettimeofday(&now, nullptr);
    return static_cast<uint64_t>(now.tv_sec) * 1000 + now.tv_usec / 1000;
#endif
}

int from_hex(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

bool load_auth_key(const char *hex)
{
    std::array<uint8_t, 16> key{};
    if (std::strlen(hex) != key.size() * 2 || psa_crypto_init() != PSA_SUCCESS) {
        return false;
    }
    for (size_t i = 0; i < key.size(); ++i) {
        const int high = from_hex(hex[2 * i]);
        const int low = from_hex(hex[2 * i + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        key[i] = static_cast<uint8_t>((high << 4) | low);
    }
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 128);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attr, PSA_ALG_CMAC);
    const auto status = psa_import_key(&attr, key.data(), key.size(), &auth_key);
    psa_reset_key_attributes(&attr);
    return status == PSA_SUCCESS;
}

bool compute_cmac(const Packet &packet, std::array<uint8_t, 16> &result)
{
    size_t length = 0;
    return psa_mac_compute(auth_key, PSA_ALG_CMAC, packet.data(), body_size, result.data(),
                           result.size(), &length) == PSA_SUCCESS && length == result.size();
}

bool sign(Packet &packet)
{
    std::array<uint8_t, 16> result{};
    if (!compute_cmac(packet, result)) {
        return false;
    }
    std::copy_n(result.end() - tag_size, tag_size, packet.begin() + body_size);
    return true;
}

bool tag_ok(const Packet &packet)
{
    std::array<uint8_t, 16> expected{};
    if (!compute_cmac(packet, expected)) {
        return false;
    }
    uint8_t diff = 0;
    for (size_t i = 0; i < tag_size; ++i) {
        diff |= expected[expected.size() - tag_size + i] ^ packet[body_size + i];
    }
    return diff == 0;
}

bool accept(Neighbors &neighbors, const Packet &packet, uint64_t heard_ms, const char *source)
{
    Frame frame{};
    if (packet[2] != team || !decode(packet, frame) || frame.node == self) {
        return false;
    }
    const uint64_t now = local_time_ms();
    const uint64_t age = now > frame.time_ms ? now - frame.time_ms : frame.time_ms - now;
    const char *reason = nullptr;
    if (age > age_limit_ms) {
        reason = "timestamp";
    } else if (!tag_ok(packet)) {
        reason = "cmac";
    } else if (!neighbors.accept(frame, heard_ms)) {
        reason = "sequence_or_table_full";
    }
    if (reason != nullptr) {
        ESP_LOGW(tag, "RX rejected source=%s seq=%u reason=%s", source, frame.sequence, reason);
        return false;
    }
    char id[18];
    id_text(frame.node, id);
    ESP_LOGI(tag, "RX_VERIFIED source=%s node=%s seq=%u neighbors=%u",
             source, id, frame.sequence, neighbors.active_count(heard_ms));
    return true;
}

class Sequence {
public:
    bool start()
    {
        if (nvs_open("swarm", NVS_READWRITE, &nvs_) != ESP_OK) {
            return false;
        }
        const auto status = nvs_get_u32(nvs_, "radio_next", &next_);
        return status == ESP_ERR_NVS_NOT_FOUND || status == ESP_OK;
    }

    bool next(uint16_t &sequence)
    {
        if (remaining_ == 0) {
            if (nvs_set_u32(nvs_, "radio_next", next_ + sequence_block) != ESP_OK ||
                nvs_commit(nvs_) != ESP_OK) {
                return false;
            }
            remaining_ = sequence_block;
        }
        sequence = static_cast<uint16_t>(next_++);
        --remaining_;
        return true;
    }

private:
    nvs_handle_t nvs_ = 0;
    uint32_t next_ = 0;
    uint32_t remaining_ = 0;
};

void physics_task(void *)
{
    State state{};
    xQueuePeek(state_queue, &state, 0);
    TickType_t release = xTaskGetTickCount();
    xTaskDelayUntil(&release, pdMS_TO_TICKS(physics_ms));
    int64_t last_us = esp_timer_get_time();
    for (;;) {
        Timing timing{};
        for (unsigned i = 0; i < 50; ++i) {
            xTaskDelayUntil(&release, pdMS_TO_TICKS(physics_ms));
            const int64_t now_us = esp_timer_get_time();
            const int64_t period = now_us - last_us;
            last_us = now_us;
            timing.min_us = std::min(timing.min_us, period);
            timing.max_us = std::max(timing.max_us, period);
            timing.sum_us += period;

            Command command{};
            xQueuePeek(command_queue, &command, 0);
            integrate(state, command, physics_ms / 1000.0f);
            xQueueOverwrite(state_queue, &state);
        }
        xQueueOverwrite(timing_queue, &timing);
    }
}

void control_task(void *)
{
    NodeId last{};
    TickType_t release = xTaskGetTickCount();
    for (;;) {
        State state{};
        Neighbors neighbors{};
        xQueuePeek(state_queue, &state, 0);
        xQueuePeek(neighbor_queue, &neighbors, 0);
        const uint64_t now = uptime_ms();
        const NodeId leader = neighbors.leader(self, now);
        if (leader != last) {
            char id[18];
            id_text(leader, id);
            ESP_LOGI(tag, "LEADER node=%s role=%s neighbors=%u",
                     id, leader == self ? "leader" : "follower", neighbors.active_count(now));
            last = leader;
        }
        const Command command = control(state, self, neighbors, now);
        xQueueOverwrite(command_queue, &command);
        xTaskDelayUntil(&release, pdMS_TO_TICKS(control_ms));
    }
}

#if CONFIG_SWARM_SELF_TEST
void fixture_frame(Neighbors &neighbors, const NodeId &node, uint16_t sequence, uint64_t now)
{
    State state{};
    state.position = node == fixture_a ? Vec3{54, 52, 7} : Vec3{50, 44, 4};
    state.velocity = {0.25f, -0.15f, 0.10f};
    Packet packet = encode({node, state, local_time_ms(), sequence, team});
    if (sign(packet)) {
        accept(neighbors, packet, now, "local");
    }
}

bool physics_check()
{
    State state{};
    const auto start = state.position;
    state.velocity = {0.025f, 0, 0.10f};
    for (unsigned i = 0; i < 500; ++i) {
        integrate(state, {{0.025f, 0, 0.10f}, 0}, 0.02f);
    }
    const auto dx = std::lround((state.position.x - start.x) * 1000);
    const auto dz = std::lround((state.position.z - start.z) * 1000);
    const bool pass = std::abs(dx - 250) <= 2 && std::abs(dz - 1000) <= 2;
    ESP_LOGI(tag, "PHYSICS_CHECK dx_mm=%ld dz_mm=%ld result=%s", dx, dz, pass ? "PASS" : "FAIL");
    return pass;
}
#endif

void radio_task(void *)
{
    RadioHal hal;
    Module module(&hal, 18, irq_pin, 23, 33);
    SX1276 radio(&module);
    const auto frequency = CONFIG_SWARM_FREQ_KHZ / 1000.0f;
    int status = radio.begin(frequency, CONFIG_SWARM_BW_KHZ, CONFIG_SWARM_SF, CONFIG_SWARM_CR,
                             RADIOLIB_SX127X_SYNC_WORD, CONFIG_SWARM_TX_DBM, 8);
    if (status == RADIOLIB_ERR_NONE) {
        status = radio.setCRC(true);
    }
    if (status == RADIOLIB_ERR_NONE) {
        status = radio.startReceive();
    }
    bool radio_ok = status == RADIOLIB_ERR_NONE;
    if (radio_ok) {
        ESP_LOGI(tag, "RADIO_READY sx1276 freq_khz=%d bw_khz=%d sf=%d cr=4/%d airtime_us=%lu"
                      " sync=0x%02x preamble=8 crc=1 power_dbm=%d",
                 CONFIG_SWARM_FREQ_KHZ, CONFIG_SWARM_BW_KHZ, CONFIG_SWARM_SF, CONFIG_SWARM_CR,
                 static_cast<unsigned long>(radio.getTimeOnAir(Packet{}.size())),
                 RADIOLIB_SX127X_SYNC_WORD, CONFIG_SWARM_TX_DBM);
    } else {
        ESP_LOGE(tag, "RADIO_INIT_FAILED status=%d", status);
    }

    Neighbors neighbors{};
#if CONFIG_SWARM_SELF_TEST
    neighbors.timeout_ms = 1500;
    const uint64_t start = uptime_ms();
    uint64_t next = start;
    uint16_t sequence = 0;
#else
    const auto airtime_us = radio_ok ? radio.getTimeOnAir(Packet{}.size()) : 0;
    const uint64_t period = std::max<uint64_t>(CONFIG_SWARM_TX_PERIOD_MS,
                                               (airtime_us * 100ULL + 999) / 1000);
    neighbors.timeout_ms = period * 3 + period / 2;
    ESP_LOGI(tag, "RADIO_SCHEDULE period_ms=%llu timeout_ms=%lu",
             static_cast<unsigned long long>(period), static_cast<unsigned long>(neighbors.timeout_ms));
    uint64_t next = uptime_ms();
    Sequence sequences;
    const bool persistent = sequences.start();
    if (!persistent) {
        ESP_LOGE(tag, "LoRa TX disabled: unable to reserve persistent sequence numbers");
    }
#endif
    xQueueOverwrite(neighbor_queue, &neighbors);

    for (;;) {
        const uint64_t now = uptime_ms();
        if (radio_ok && gpio_get_level(static_cast<gpio_num_t>(irq_pin))) {
            Packet packet{};
            const auto received_size = radio.getPacketLength();
            if (received_size == packet.size()) {
                const auto result = radio.readData(packet.data(), packet.size());
#if !CONFIG_SWARM_SELF_TEST
                if (result == RADIOLIB_ERR_NONE && clock_is_synced() &&
                    accept(neighbors, packet, now, "lora")) {
                    xQueueOverwrite(neighbor_queue, &neighbors);
                }
#else
                (void)result;
#endif
            }
            const auto receive_status = radio.startReceive();
            if (receive_status != RADIOLIB_ERR_NONE) {
                ESP_LOGE(tag, "RADIO_RX_RESTART_FAILED status=%d", receive_status);
                radio_ok = false;
            }
        }
#if CONFIG_SWARM_SELF_TEST
        if (now >= next) {
            const auto phase = (now - start) % 16000;
            if (phase < 3500 || (phase >= 8500 && phase < 11000)) {
                fixture_frame(neighbors, fixture_a, sequence, now);
            }
            if (phase < 6500 || phase >= 12500) {
                fixture_frame(neighbors, fixture_b, sequence, now);
            }
            ++sequence;
            next = now + 500;
            xQueueOverwrite(neighbor_queue, &neighbors);
        }
#else
        if (radio_ok && persistent && clock_is_synced() && now >= next) {
            uint16_t sequence;
            if (sequences.next(sequence)) {
                State state{};
                xQueuePeek(state_queue, &state, 0);
                Packet packet = encode({self, state, local_time_ms(), sequence, team});
                if (sign(packet)) {
                    const auto sent = radio.transmit(packet.data(), packet.size());
                    ESP_LOGI(tag, "LORA_TX seq=%u status=%d neighbors=%u",
                             sequence, sent, neighbors.active_count(now));
                    const auto receive_status = radio.startReceive();
                    if (receive_status != RADIOLIB_ERR_NONE) {
                        ESP_LOGE(tag, "RADIO_RX_RESTART_FAILED status=%d", receive_status);
                        radio_ok = false;
                    }
                }
            } else {
                ESP_LOGE(tag, "LoRa sequence reservation failed");
            }
            next = uptime_ms() + period + esp_random() % std::max<uint64_t>(1, period / 10);
        }
#endif
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void telemetry_task(void *)
{
    uint16_t sequence = 0;
    TickType_t release = xTaskGetTickCount();
    for (;;) {
#if CONFIG_SWARM_SELF_TEST
        const bool time_ready = true;
#else
        const bool time_ready = clock_is_synced();
#endif
        if (time_ready && mqtt_ready()) {
            State state{};
            xQueuePeek(state_queue, &state, 0);
            Packet packet = encode({self, state, local_time_ms(), sequence++, team});
            char json[384];
            if (sign(packet)) {
                const int length = to_json(packet, json, sizeof(json));
                if (length < 0 || !publish_telemetry(json, length)) {
                    ESP_LOGW(tag, "MQTT publish failed");
                }
            }
        }
        xTaskDelayUntil(&release, pdMS_TO_TICKS(telemetry_ms));
    }
}

void start_task(TaskFunction_t task, const char *name, unsigned stack, unsigned priority)
{
    ESP_ERROR_CHECK(xTaskCreate(task, name, stack, nullptr, priority, nullptr) == pdPASS
                        ? ESP_OK : ESP_ERR_NO_MEM);
}

} // namespace

extern "C" void app_main()
{
    const int frequency = CONFIG_SWARM_FREQ_KHZ;
    const int bw = CONFIG_SWARM_BW_KHZ;
    if ((frequency != 868100 && frequency != 868300 && frequency != 868500) ||
        (bw != 125 && bw != 250 && bw != 500)) {
        ESP_LOGE(tag, "Unsupported LoRa channel or bandwidth");
        return;
    }
#if CONFIG_SWARM_SELF_TEST
    self = fixture_self;
    // Public key for the local-only fixture.
    constexpr char key[] = "434f4d50303232312d4c4f43414c2d31";
    if (!load_auth_key(key) || !physics_check() || !start_mqtt_test_broker()) {
        ESP_LOGE(tag, "Self-test initialization failed");
        return;
    }
    ESP_LOGI(tag, "BOOT mode=self-test team=%u lora_tx=disabled", team);
#else
    if ((team < 20) != (frequency == 868500)) {
        ESP_LOGE(tag, "Use team IDs 0–19 on the demo channel and 20+ on test channels");
        return;
    }
    ESP_ERROR_CHECK(esp_read_mac(self.data(), ESP_MAC_WIFI_STA));
    if (!load_auth_key(CONFIG_SWARM_KEY_HEX)) {
        ESP_LOGE(tag, "Set the 32-character team authentication key in menuconfig");
        return;
    }
    const auto nvs_status = nvs_flash_init();
    if (nvs_status != ESP_OK) {
        ESP_LOGE(tag, "NVS init failed: %s", esp_err_to_name(nvs_status));
        return;
    }
    if (!start_network(CONFIG_SWARM_WIFI_SSID, CONFIG_SWARM_WIFI_PASSWORD,
                       CONFIG_SWARM_MQTT_URI, CONFIG_SWARM_NTP_SERVER)) {
        return;
    }
    char local_id[18];
    id_text(self, local_id);
    ESP_LOGI(tag, "BOOT mode=live team=%u node=%s", team, local_id);
#endif

    state_queue = xQueueCreate(1, sizeof(State));
    command_queue = xQueueCreate(1, sizeof(Command));
    neighbor_queue = xQueueCreate(1, sizeof(Neighbors));
    timing_queue = xQueueCreate(1, sizeof(Timing));
    ESP_ERROR_CHECK(state_queue && command_queue && neighbor_queue && timing_queue
                        ? ESP_OK : ESP_ERR_NO_MEM);
    State initial{};
    initial.position.x += (self[5] % 9) - 4;
    initial.position.y += (self[4] % 9) - 4;
    xQueueOverwrite(state_queue, &initial);

    start_task(physics_task, "physics", 4096, 5);
    start_task(control_task, "swarm_control", 4096, 4);
    start_task(radio_task, "radio_io", 6144, 3);
    start_task(telemetry_task, "telemetry", 6144, 2);

    Timing timing{};
    while (xQueueReceive(timing_queue, &timing, portMAX_DELAY) == pdTRUE) {
        State state{};
        xQueuePeek(state_queue, &state, 0);
        ESP_LOGI(tag, "PHYSICS_50HZ samples=50 min_us=%" PRId64 " mean_us=%" PRId64
                 " max_us=%" PRId64 " xyz_mm=%ld,%ld,%ld",
                 timing.min_us, timing.sum_us / 50, timing.max_us,
                 std::lround(state.position.x * 1000), std::lround(state.position.y * 1000),
                 std::lround(state.position.z * 1000));
    }
}
