#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "freertos/task.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "time_sync.h"
#include "neighbors.h"

// Physics and controller are deliberately separated by a one-element queue.
// 限制三维速度的总大小。按同一比例缩小三个分量，方向就不会变。
static Vec limit(Vec v, float max)
{
    float length = sqrtf(v.x*v.x + v.y*v.y + v.z*v.z);
    if (length <= max) return v;
    float k = max / length;
    return (Vec){v.x*k, v.y*k, v.z*k};
}

// 位置等于原位置加上速度乘时间。碰到墙时，只停掉垂直于这面墙的速度。
static void move_axis(float *position, float *speed, float dt)
{
    *position += *speed * dt;
    if (*position <= 0 || *position >= 100) {
        *position = fminf(100, fmaxf(0, *position));
        *speed = 0;
    }
}

// 每 20 毫秒走一步。命令太旧就减速。速度上限 3 米每秒，加速度上限 2 米每平方秒。
void physics_task(void *arg)
{
    Drone d = {.pos = {30 + me[4] % 40, 30 + me[5] % 40, 40}};
    float dt = PHYSICS_MS / 1000.0f;
    TickType_t wake = xTaskGetTickCount();
    int64_t last = 0;
    for (;;) {
        int64_t start = esp_timer_get_time();
        if (last) jitter_us = llabs(start - last - PHYSICS_MS * 1000);
        last = start;

        Command c = {0};
        xQueuePeek(command_q, &c, 0);   // 最后的 0 表示不等其他任务
        if (now_ms() - c.made_ms >= COMMAND_TIMEOUT_MS) c = (Command){0};
        Vec change = {c.vel.x - d.vel.x, c.vel.y - d.vel.y, c.vel.z - d.vel.z};
        change = limit(change, 2 * dt);
        d.vel.x += change.x;
        d.vel.y += change.y;
        d.vel.z += change.z;
        move_axis(&d.pos.x, &d.vel.x, dt);
        move_axis(&d.pos.y, &d.vel.y, dt);
        move_axis(&d.pos.z, &d.vel.z, dt);
        d.yaw = remainderf(d.yaw + c.turn * dt, 2 * M_PI);
        xQueueOverwrite(position_q, &d);
        physics_count++;
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(PHYSICS_MS));
    }
}

// 领队沿圆周飞。跟随者靠近领队、向群体中心靠拢、保持相似速度，太近就往外让。
static Vec choose_velocity(Drone d, const Table *table, int leader)
{
    if (leader == -1) {
        float x = d.pos.x - 50, y = d.pos.y - 50;
        float angle = atan2f(y, x);
        float correction = 0.1f * (18 - hypotf(x, y));  // 偏离 18 米半径就修正
        return (Vec){-sinf(angle) + correction*cosf(angle),
                      cosf(angle) + correction*sinf(angle), 0.2f*(40 - d.pos.z)};
    }

    Vec group = {0}, avoid = {0}, follow = {0};
    int count = 0;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (!table->row[i].active) continue;
        Drone other = table->row[i].drone;
        Vec gap = {other.pos.x - d.pos.x, other.pos.y - d.pos.y, other.pos.z - d.pos.z};
        group.x += other.vel.x + 0.08f*gap.x;
        group.y += other.vel.y + 0.08f*gap.y;
        group.z += other.vel.z + 0.08f*gap.z;
        count++;
        if (i == leader) {
            follow.x = other.vel.x + 0.1f*gap.x;
            follow.y = other.vel.y + 0.1f*gap.y;
            follow.z = other.vel.z + 0.1f*gap.z;
        }
        float distance = sqrtf(gap.x*gap.x + gap.y*gap.y + gap.z*gap.z);
        if (distance < 8) {
            float k = 0.3f * (8 - distance) / fmaxf(distance, 0.1f);
            avoid.x -= k * gap.x;
            avoid.y -= k * gap.y;
            avoid.z -= k * gap.z;
        }
    }
    // 走到这里时，至少有一名活跃邻居，也就是刚才选出的领队。
    return (Vec){0.7f*follow.x + 0.3f*group.x/count + avoid.x,
                 0.7f*follow.y + 0.3f*group.y/count + avoid.y,
                 0.7f*follow.z + 0.3f*group.z/count + avoid.z};
}

// 每 100 毫秒读一次副本。先选领队，再算目标速度和转向，最后把命令交给物理任务。
void control_task(void *arg)
{
    static Table table;
    uint8_t previous[6] = {0};
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        Drone d;
        if (xQueuePeek(position_q, &d, 0)) {
            xQueuePeek(table_q, &table, 0);
            // Even if radio is delayed, locally stale peers cannot steer the vehicle.
            expire_neighbors(&table, now_ms(), false);
            int leader = elect(&table);
            const uint8_t *id = leader == -1 ? me : table.row[leader].id;
            if (memcmp(id, previous, 6) != 0) {
                printf("LEADER,%lld," ID_TEXT "\n", time_now_us()/1000, MAC2STR(id));
                memcpy(previous, id, 6);
            }
            Vec v = limit(choose_velocity(d, &table, leader), 3);
            float angle = atan2f(v.y, v.x);
            float turn = remainderf(angle - d.yaw, 2 * M_PI);
            turn = fminf(M_PI/3, fmaxf(-M_PI/3, turn));  // 最多每秒转 60 度
            Command c = {v, turn, now_ms()};
            xQueueOverwrite(command_q, &c);
        }
        control_count++;
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(CONTROL_MS));
    }
}
