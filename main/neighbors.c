#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include "esp_mac.h"
#include "mbedtls/constant_time.h"
#include "time_sync.h"
#include "neighbors.h"

// Local election has no extra messages: compare all six ID bytes.
// 先假设自己领队。逐个比较活跃邻居的完整 MAC，留下最小的，返回 -1 表示自己。
int elect(const Table *table)
{
    int leader = -1;
    const uint8_t *smallest = me;
    for (int i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &table->row[i];
        if (p->active && memcmp(p->id, smallest, 6) < 0) {
            smallest = p->id;
            leader = i;
        }
    }
    return leader;
}

// 新鲜度判断。返回 NULL 表示通过，否则返回拒绝原因。这里绝不修改邻居表。
static const char *freshness_check(const Peer *old, uint16_t seq, int64_t sent, int64_t now)
{
    if (llabs(now - sent) > WINDOW_MS) return "TIME";   // 比较两块板的校准时间
    if (!old) return NULL;                            // 第一次见到这位同伴
    if (old->active) {
        uint16_t change = seq - old->seq;              // 65535 到 0 也算前进 1
        if (change == 0) return "REPLAY";
        if (change >= 32768) return "OLD";             // 反向或方向不明
    }
    if (sent <= old->sent_ms) return "TIME";           // 离线重回时也要比上次新
    return NULL;
}

// 收到一包，先验标签，再看是不是同组、是不是自己。所有判断都通过才写回一行。
const char *accept_packet(Table *table, const Packet *p, size_t length, int64_t now)
{
    if (length != sizeof(Packet)) return "LENGTH";
    if (p->version != 1) return "VERSION";
    uint8_t expected[4];
    if (!make_tag(p, expected) || mbedtls_ct_memcmp(expected, p->tag, 4)) return "TAG";
    if (p->flags != 0) return "FLAGS";
    if (p->team != team_id) return "TEAM";
    if (memcmp(p->id, me, 6) == 0) return "SELF";
    if (ntohs(p->millis) >= 1000 || ntohs(p->heading) >= 36000) return "RANGE";
    if (ntohl(p->x) > 100000 || ntohl(p->y) > 100000 || ntohl(p->z) > 100000) return "RANGE";

    // 找到原有记录，或者记住一个可用的位置。
    Peer *old = NULL, *space = NULL;
    for (int i = 0; i < MAX_PEERS; i++) {
        Peer *r = &table->row[i];
        if (r->sent_ms && memcmp(r->id, p->id, 6) == 0) old = r;
        if (!r->active && (!space || r->heard_ms < space->heard_ms)) space = r;
    }
    int64_t sent = 1000LL * ntohl(p->seconds) + ntohs(p->millis);
    uint16_t seq = ntohs(p->seq);
    const char *why = freshness_check(old, seq, sent, now);
    if (why) return why;
    Peer *dest = old ? old : space;
    if (!dest) return "FULL";

    // 转回米和世界速度。负数表示朝相反方向运动。
    float yaw = ntohs(p->heading) * M_PI / 18000;
    float f = (int32_t)ntohl(p->forward) / 1000.0f;
    float l = (int32_t)ntohl(p->left) / 1000.0f;
    float u = (int32_t)ntohl(p->up) / 1000.0f;
    if (f*f + l*l + u*u > 400.0f) return "RANGE";
    Drone d = {
        .pos = {ntohl(p->x)/1000.0f, ntohl(p->y)/1000.0f, ntohl(p->z)/1000.0f},
        .vel = {f*cosf(yaw) - l*sinf(yaw), f*sinf(yaw) + l*cosf(yaw), u},
        .yaw = yaw
    };
    *dest = (Peer){.seq=seq, .sent_ms=sent, .heard_ms=now_ms(), .drone=d, .active=true};
    memcpy(dest->id, p->id, 6);
    return NULL;
}

// Use monotonic arrival time for expiry, independent of NTP corrections.
// Only the radio's authoritative table emits GONE; controller uses its own copy.
bool expire_neighbors(Table *table, int64_t monotonic_ms, bool emit_log)
{
    bool changed = false;
    for (int i = 0; i < MAX_PEERS; i++) {
        Peer *p = &table->row[i];
        if (p->active && monotonic_ms - p->heard_ms >= EXPIRE_MS) {
            p->active = false;
            changed = true;
            if (emit_log) {
                printf("GONE,%lld," ID_TEXT "\n", time_now_us()/1000, MAC2STR(p->id));
            }
        }
    }
    return changed;
}
