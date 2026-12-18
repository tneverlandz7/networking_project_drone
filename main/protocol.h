#pragma once
#include <stddef.h>
#include "state.h"

// packed 禁止编译器在字段之间留空。多字节整数写入时转成网络字节序，读时再转回来。
typedef struct __attribute__((packed)) {
    uint8_t version, flags, team, id[6];
    uint16_t seq;
    uint32_t seconds;
    uint16_t millis;
    uint32_t x, y, z, forward, left, up;
    uint16_t heading;
    uint8_t tag[4];
} Packet;

_Static_assert(sizeof(Packet) == STATE_PACKET_BYTES, "LoRa wire contract");
_Static_assert(offsetof(Packet, tag) == STATE_BODY_BYTES, "CMAC body length");
bool protocol_init(void);
bool make_tag(const Packet *packet, uint8_t tag[4]);
bool pack_state(Packet *packet, Drone drone, uint16_t seq);
