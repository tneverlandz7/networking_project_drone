#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace swarm {

using NodeId = std::array<uint8_t, 6>;

struct Vec3 {
    float x = 0;
    float y = 0;
    float z = 0;
};

struct State {
    Vec3 position{48, 50, 5};
    Vec3 velocity{};
    float yaw = 0;
};

struct Command {
    Vec3 velocity{};
    float yaw_rate = 0;
};

struct Frame {
    NodeId node{};
    State state{};
    uint64_t time_ms = 0;
    uint16_t sequence = 0;
    uint8_t team = 0;
};

struct Neighbor {
    Frame frame{};
    uint64_t heard_ms = 0;
    bool used = false;
};

struct Neighbors {
    std::array<Neighbor, 16> entries{};
    uint32_t timeout_ms = 0;

    bool active(const Neighbor &entry, uint64_t now) const;
    bool accept(const Frame &frame, uint64_t now);
    NodeId leader(const NodeId &self, uint64_t now) const;
    unsigned active_count(uint64_t now) const;
};

void integrate(State &state, const Command &command, float dt);
Command control(const State &state, const NodeId &self, const Neighbors &neighbors,
                uint64_t now);
constexpr size_t body_size = 43;
constexpr size_t tag_size = 4;
using Packet = std::array<uint8_t, body_size + tag_size>;

Packet encode(const Frame &frame);
bool decode(const Packet &packet, Frame &frame);
int to_json(const Packet &packet, char *output, size_t capacity);
void id_text(const NodeId &id, char (&output)[18]);

} // namespace swarm
