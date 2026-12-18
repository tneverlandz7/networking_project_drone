#pragma once
#include "protocol.h"

int elect(const Table *table);
const char *accept_packet(Table *table, const Packet *packet, size_t length, int64_t utc);
bool expire_neighbors(Table *table, int64_t monotonic_ms, bool emit_log);
