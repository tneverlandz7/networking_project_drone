#include <stdio.h>
#include <arpa/inet.h>
#include "runtime.h"
#include "freertos/task.h"
#include "esp_mac.h"
#include "mqtt_client.h"
#include "time_sync.h"
#include "protocol.h"

esp_mqtt_client_handle_t mqtt;

// 把和 LoRa 一样的字段写成老师要求的 JSON。标签来自二进制正文，不能对字符串重新算。
static void publish_state(Drone d, uint16_t seq)
{
    Packet p;
    if (!pack_state(&p, d, seq)) return;
    char json[384];
    int n = snprintf(json, sizeof json,
        "{\"version\":1,\"flags\":0,\"team_id\":%u,\"node_id\":\"" ID_TEXT "\","
        "\"seq\":%u,\"ts_s\":%u,\"ts_ms\":%u,\"x_mm\":%u,\"y_mm\":%u,\"z_mm\":%u,"
        "\"vx_mms\":%d,\"vy_mms\":%d,\"vz_mms\":%d,\"heading_cd\":%u,"
        "\"mac_tag\":\"%02x%02x%02x%02x\"}",
        team_id, MAC2STR(me), seq, (unsigned)ntohl(p.seconds), ntohs(p.millis),
        (unsigned)ntohl(p.x), (unsigned)ntohl(p.y), (unsigned)ntohl(p.z),
        (int)ntohl(p.forward), (int)ntohl(p.left), (int)ntohl(p.up), ntohs(p.heading),
        p.tag[0], p.tag[1], p.tag[2], p.tag[3]);
    if (n <= 0 || n >= sizeof json) return;
    int id = esp_mqtt_client_publish(mqtt, TOPIC, json, n, 0, 0);
    printf("PUB,%lld,%u,%s\n", time_now_us()/1000, seq, id < 0 ? "FAIL" : "ACCEPTED");
}

// 低优先级任务定期读取位置。保留最容易解释的运行计数和最近一次物理周期误差。
void telemetry_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    unsigned count = 0;
    for (;;) {
        Drone d;
        if (xQueuePeek(position_q, &d, 0)) {
            printf("POS,%lld," ID_TEXT ",%.2f,%.2f,%.2f\n",
                   time_now_us()/1000, MAC2STR(me), d.pos.x, d.pos.y, d.pos.z);
            if (online) publish_state(d, (uint16_t)count);
            count++;
            if (count % REPORT_HZ == 0) {
                printf("TASK,physics=%u,control=%u,radio=%u,telemetry=%u,jitter_us=%u\n",
                       physics_count, control_count, radio_count, count, jitter_us);
            }
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1000 / REPORT_HZ));
    }
}
