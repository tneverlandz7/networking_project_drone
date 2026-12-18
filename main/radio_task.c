#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include "runtime.h"
#include "freertos/task.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "nvs.h"
#include "time_sync.h"
#include "lora_transport.h"
#include "neighbors.h"

// Retain the original rejection names and CSV schema. Aggregate diagnostics
// are emitted separately so the existing TABLE/RX/TX readers remain compatible.
typedef struct {
    unsigned accepted, length, version, tag, flags, team, self, range;
    unsigned time, replay, old, full, transport;
} RxStats;

static void count_rejection(RxStats *s, const char *reason)
{
    if      (!strcmp(reason, "LENGTH"))  s->length++;
    else if (!strcmp(reason, "VERSION")) s->version++;
    else if (!strcmp(reason, "TAG"))     s->tag++;
    else if (!strcmp(reason, "FLAGS"))   s->flags++;
    else if (!strcmp(reason, "TEAM"))    s->team++;
    else if (!strcmp(reason, "SELF"))    s->self++;
    else if (!strcmp(reason, "RANGE"))   s->range++;
    else if (!strcmp(reason, "TIME"))    s->time++;
    else if (!strcmp(reason, "REPLAY"))  s->replay++;
    else if (!strcmp(reason, "OLD"))     s->old++;
    else if (!strcmp(reason, "FULL"))    s->full++;
}

static void log_rx_stats(const RxStats *s)
{
    printf("SECURITY,%lld," ID_TEXT ",ok=%u,length=%u,version=%u,tag=%u,"
           "flags=%u,team=%u,self=%u,range=%u,time=%u,replay=%u,old=%u,full=%u,transport=%u\n",
           time_now_us()/1000, MAC2STR(me), s->accepted, s->length, s->version,
           s->tag, s->flags, s->team, s->self, s->range, s->time,
           s->replay, s->old, s->full, s->transport);
}

// 每用一段序号，先在闪存里记好下段起点。重启可以跳号，但不能又从旧号码开始。
static uint16_t next_sequence(void)
{
    static uint64_t next, end;
    if (next == end) {
        nvs_handle_t store;
        ESP_ERROR_CHECK(nvs_open("cw1_radio", NVS_READWRITE, &store));
        esp_err_t result = nvs_get_u64(store, "next", &next);
        if (result == ESP_ERR_NVS_NOT_FOUND) next = 0;
        else ESP_ERROR_CHECK(result);
        end = next + SEQUENCE_BLOCK;
        ESP_ERROR_CHECK(nvs_set_u64(store, "next", end));
        ESP_ERROR_CHECK(nvs_commit(store));
        nvs_close(store);
    }
    return (uint16_t)next++;
}

// The original TABLE and SWARM fields and order are preserved.
static void log_table(const Table *table)
{
    char list[13 * MAX_PEERS + 1] = {0};
    char followers[13 * MAX_PEERS + 1] = {0};
    int used = 0, followers_used = 0;
    int leader = elect(table);
    const uint8_t *leader_id = leader < 0 ? me : table->row[leader].id;

    if (leader >= 0) {
        followers_used = snprintf(followers, sizeof followers, "," ID_TEXT, MAC2STR(me));
    }
    for (int i = 0; i < MAX_PEERS; i++) {
        if (!table->row[i].active) continue;
        const uint8_t *id = table->row[i].id;
        used += snprintf(list + used, sizeof list - used, "," ID_TEXT, MAC2STR(id));
        if (i != leader) {
            followers_used += snprintf(followers + followers_used,
                sizeof followers - followers_used, "," ID_TEXT, MAC2STR(id));
        }
    }
    int64_t utc = time_now_us() / 1000;
    printf("TABLE,%lld," ID_TEXT "%s\n", utc, MAC2STR(me), list);
    printf("SWARM,%lld,leader=" ID_TEXT ",followers=%s\n",
           utc, MAC2STR(leader_id), followers_used ? followers + 1 : "none");
}

// 只有这一个任务用 LoRa。接收时更新邻居表，到点再发自己的状态。
void radio_task(void *arg)
{
    static Table table;
    RxStats stats = {0};
    lora_config_t config = {
        .frequency_hz = team_id < 20 ? 868500000 : 868300000,
        .bandwidth_hz = 250000, .spreading_factor = 7, .coding_rate_denominator = 5,
        .preamble_symbols = 8, .sync_word = 0x12, .tx_power_dbm = 5
    };
    ESP_ERROR_CHECK(lora_transport_init(&config));
    int64_t next_send = now_ms() + SEND_MS + esp_random() % 1500;
    int64_t next_table = 0, next_security = 0;
    for (;;) {
        radio_count++;
        int64_t now = now_ms();
        bool changed = expire_neighbors(&table, now, true);

        Packet packet;
        size_t length = 0;
        esp_err_t result = lora_transport_receive((uint8_t *)&packet, sizeof packet, &length, NULL, 0);
        if (result == ESP_OK) {
            int64_t utc = time_now_us()/1000;
            const char *why = accept_packet(&table, &packet, length, utc);
            if (why) {
                count_rejection(&stats, why);
                printf("RX,%lld,-,-,%s\n", utc, why);
            }
            else {
                stats.accepted++;
                changed = true;
                printf("RX,%lld," ID_TEXT ",%u,OK\n", utc, MAC2STR(packet.id), ntohs(packet.seq));
            }
        } else if (result != ESP_ERR_TIMEOUT) {
            stats.transport++;
            printf("RX,%lld,-,-,%s\n", time_now_us()/1000, esp_err_to_name(result));
        }
        if (changed) xQueueOverwrite(table_q, &table);

        if (now >= next_table) {
            log_table(&table);
            next_table = now + TABLE_REPORT_MS;
        }
        if (now >= next_security) {
            log_rx_stats(&stats);
            next_security = now + 10000;
        }

        Drone d;
        if (now >= next_send && xQueuePeek(position_q, &d, 0)) {
            uint16_t seq = next_sequence();
            if (pack_state(&packet, d, seq)) {
                result = lora_transport_send((uint8_t *)&packet, sizeof packet, 200);
                printf("TX,%lld," ID_TEXT ",%u,%s\n", time_now_us()/1000, MAC2STR(me), seq,
                       result == ESP_OK ? "OK" : "FAIL");
            } else {
                printf("TX,%lld," ID_TEXT ",%u,FAIL\n", time_now_us()/1000, MAC2STR(me), seq);
            }
            next_send = now_ms() + SEND_MS + esp_random() % 101;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
