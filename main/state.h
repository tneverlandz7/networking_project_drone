#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cw1_config.h"

// 板内用米、秒和弧度。姿态只用一个水平朝向角 yaw，速度沿世界坐标的三个轴。
typedef struct { float x, y, z; } Vec;
typedef struct { Vec pos, vel; float yaw; } Drone;
typedef struct { Vec vel; float turn; int64_t made_ms; } Command;
typedef struct {
    uint8_t id[6];
    uint16_t seq;
    int64_t sent_ms, heard_ms;   // 发件人的校准时间、本机接纳时刻
    Drone drone;
    bool active;
} Peer;
typedef struct { Peer row[MAX_PEERS]; } Table;
