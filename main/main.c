/*
 * COMP0221 CW1 — original student implementation reorganized by responsibility.
 * Change only TEAM_ID here for the demonstrator's assigned team.
 */
#define TEAM_ID       187     // 同组填同一个数。课堂用老师分配的 0～19，练习用 20～255。

#include <stdio.h>
#include "runtime.h"
#include "freertos/task.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "mqtt_client.h"
#include "wifi_psk.h"
#include "time_sync.h"
#include "secrets.h"
#include "protocol.h"

const uint8_t team_id = TEAM_ID;
uint8_t me[6];
bool online;
QueueHandle_t position_q, command_q, table_q;
atomic_uint physics_count, control_count, radio_count, jitter_us;
extern esp_mqtt_client_handle_t mqtt;

_Static_assert(TEAM_ID >= 0 && TEAM_ID <= 255, "team ID range");
_Static_assert(REPORT_HZ >= 2 && REPORT_HZ <= 5 && SEND_MS >= 5000, "task/radio rates");

// 本机开机后走了多少毫秒，用于测量间隔。跨板比较才需要校准后的时间。
int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

// 读本机地址，准备三个单格队列。联网时先拿到正确时间，再让四个任务分别工作。
void app_main(void)
{
    ESP_ERROR_CHECK(esp_efuse_mac_get_default(me));
    printf("BOOT," ID_TEXT ",team=%d\n", MAC2STR(me), TEAM_ID);
    position_q = xQueueCreate(1, sizeof(Drone));
    command_q = xQueueCreate(1, sizeof(Command));
    table_q = xQueueCreate(1, sizeof(Table));
    if (!position_q || !command_q || !table_q) return;

    online = sizeof(WIFI_NAME) > 1;
    if (online) {
        if (!protocol_init()) {
            puts("请检查本机组密钥或 CMAC 初始化");
            return;
        }
        ESP_ERROR_CHECK(nvs_flash_init());
        ESP_ERROR_CHECK(wifi_connect_psk(WIFI_NAME, WIFI_PASSWORD, 30000));
        ESP_ERROR_CHECK(time_sync_start(HOST, 15000));
        esp_mqtt_client_config_t config = {.broker.address.uri = "mqtt://" HOST ":1883"};
        mqtt = esp_mqtt_client_init(&config);
        if (!mqtt) return;
        ESP_ERROR_CHECK(esp_mqtt_client_start(mqtt));
    } else {
        puts("离线学习模式。只模拟一架飞机，不发无线包，不连接服务器。");
    }

    // 末尾两个数字分别是优先级和 CPU 核编号。物理最高，网络上报最低。
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(physics_task, "physics", 4096, NULL, 12, NULL, 1) == pdPASS ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(control_task, "control", 4096, NULL, 9, NULL, 1) == pdPASS ? ESP_OK : ESP_FAIL);
    if (online)
        ESP_ERROR_CHECK(xTaskCreatePinnedToCore(radio_task, "radio", 6144, NULL, 7, NULL, 1) == pdPASS ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(telemetry_task, "telemetry", 6144, NULL, 5, NULL, 1) == pdPASS ? ESP_OK : ESP_FAIL);
}
