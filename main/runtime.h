#pragma once
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "state.h"

// Initialized once by app_main; task-to-task data uses the latest-value queues.
extern bool online;
extern QueueHandle_t position_q, command_q, table_q;
extern atomic_uint physics_count, control_count, radio_count, jitter_us;

void physics_task(void *arg);
void control_task(void *arg);
void radio_task(void *arg);
void telemetry_task(void *arg);
