#pragma once
#include <stdint.h>

// Shared application constants; team ID is still configured in main.c.
extern const uint8_t team_id;
extern uint8_t me[6];
int64_t now_ms(void);
#define PHYSICS_MS     20     // 每秒更新 50 次位置
#define CONTROL_MS    100     // 每秒做 10 次飞行决定
#define SEND_MS      5400     // LoRa 发包间隔。每包约占 46 毫秒，预留空中时间余量。
#define EXPIRE_MS   17000     // 17 秒没收到有效包，邻居离线
#define WINDOW_MS    2000     // 接收时间和包内时间最多相差 2 秒
#define REPORT_HZ       2     // 可视化器每秒收到的目标更新数，取 2～5
#define HOST "10.98.230.232"    // 课堂 NTP 和 MQTT 服务器
#define TOPIC "COMP0221/swarm/0/state"
#define MAX_PEERS 16
#define ID_TEXT "%02x%02x%02x%02x%02x%02x"

#define COMMAND_TIMEOUT_MS 500
#define TABLE_REPORT_MS 2000
#define SEQUENCE_BLOCK 64
#define STATE_BODY_BYTES 43
#define STATE_PACKET_BYTES 47
