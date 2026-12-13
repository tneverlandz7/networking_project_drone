#include <inttypes.h>
#include <stdint.h>

#include "esp_chip_info.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

enum {
    PERIOD_MS = 20,
    PERIODS_PER_REPORT = 50,
    TIMING_TASK_PRIORITY = 5,
    TIMING_TASK_STACK_BYTES = 3072,
};

_Static_assert((PERIOD_MS * configTICK_RATE_HZ) % 1000 == 0,
               "A 20 ms period must align with the FreeRTOS tick");

typedef struct {
    int64_t min_period_us;
    int64_t max_period_us;
    int64_t total_period_us;
} timing_window_t;

static const char *const TAG = "cw1";

static void measure_periods(void *arg)
{
    QueueHandle_t reports = arg;
    TickType_t wake_tick = xTaskGetTickCount();
    xTaskDelayUntil(&wake_tick, pdMS_TO_TICKS(PERIOD_MS));
    int64_t previous_start_us = esp_timer_get_time();

    for (;;) {
        timing_window_t window = {.min_period_us = INT64_MAX};
        for (unsigned i = 0; i < PERIODS_PER_REPORT; ++i) {
            xTaskDelayUntil(&wake_tick, pdMS_TO_TICKS(PERIOD_MS));
            const int64_t started_us = esp_timer_get_time();
            const int64_t period_us = started_us - previous_start_us;
            previous_start_us = started_us;

            if (period_us < window.min_period_us) {
                window.min_period_us = period_us;
            }
            if (period_us > window.max_period_us) {
                window.max_period_us = period_us;
            }
            window.total_period_us += period_us;
        }
        xQueueOverwrite(reports, &window);
    }
}

void app_main(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    ESP_LOGI(TAG, "BOOT target=%s cores=%u revision=%u esp_idf=%s",
             CONFIG_IDF_TARGET, (unsigned)chip.cores, (unsigned)chip.revision,
             esp_get_idf_version());

    QueueHandle_t reports = xQueueCreate(1, sizeof(timing_window_t));
    if (reports == NULL) {
        ESP_LOGE(TAG, "Unable to create timing report queue");
        return;
    }
    if (xTaskCreate(measure_periods, "timing_probe", TIMING_TASK_STACK_BYTES, reports,
                    TIMING_TASK_PRIORITY, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Unable to start timing task");
        vQueueDelete(reports);
        return;
    }

    timing_window_t window;
    while (xQueueReceive(reports, &window, portMAX_DELAY) == pdTRUE) {
        ESP_LOGI(TAG, "TIMING samples=%u target_us=%u min_us=%" PRId64
                      " mean_us=%" PRId64 " max_us=%" PRId64,
                 (unsigned)PERIODS_PER_REPORT, (unsigned)(PERIOD_MS * 1000),
                 window.min_period_us, window.total_period_us / PERIODS_PER_REPORT,
                 window.max_period_us);
    }
}
