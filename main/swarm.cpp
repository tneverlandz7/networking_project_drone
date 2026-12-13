#include "swarm.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <inttypes.h>

namespace swarm {
namespace {

constexpr float pi = 3.14159265358979323846f;
constexpr float full_turn = 2 * pi;
constexpr float world_size = 100;
constexpr float max_horizontal = 3;
constexpr float max_vertical = 1;
constexpr float horizontal_acceleration = 2;
constexpr float vertical_acceleration = 1;
constexpr float max_yaw_rate = 1.5f;
constexpr uint8_t protocol_version = 1;

Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 scale(Vec3 v, float s) { return {v.x * s, v.y * s, v.z * s}; }

float angle(float radians)
{
    return std::remainder(radians, full_turn);
}

float approach(float previous, float target, float limit)
{
    return previous + std::clamp(target - previous, -limit, limit);
}

void bound_axis(float &position, float &velocity)
{
    position = std::clamp(position, 0.0f, world_size);
    if ((position == 0 && velocity < 0) || (position == world_size && velocity > 0)) {
        velocity = 0;
    }
}

void put(Packet &packet, size_t offset, uint32_t value, size_t size)
{
    for (size_t i = size; i > 0; --i) {
        packet[offset + i - 1] = static_cast<uint8_t>(value);
        value >>= 8;
    }
}

uint32_t get(const Packet &packet, size_t offset, size_t size)
{
    uint32_t value = 0;
    for (size_t i = 0; i < size; ++i) {
        value = (value << 8) | packet[offset + i];
    }
    return value;
}

int32_t signed_field(const Packet &packet, size_t offset)
{
    const uint32_t bits = get(packet, offset, 4);
    int32_t value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

} // namespace

bool Neighbors::active(const Neighbor &entry, uint64_t now) const
{
    return entry.used && now - entry.heard_ms < timeout_ms;
}

bool Neighbors::accept(const Frame &frame, uint64_t now)
{
    Neighbor *slot = nullptr;
    for (auto &entry : entries) {
        if (entry.used && entry.frame.node == frame.node) {
            const auto advance = static_cast<uint16_t>(frame.sequence - entry.frame.sequence);
            if (advance == 0 || advance >= 0x8000 || frame.time_ms <= entry.frame.time_ms) {
                return false;
            }
            slot = &entry;
            break;
        }
        if (!entry.used || (!active(entry, now) &&
                           (slot == nullptr || (slot->used && entry.heard_ms < slot->heard_ms)))) {
            slot = &entry;
        }
    }
    if (slot == nullptr) {
        return false;
    }
    *slot = Neighbor{frame, now, true};
    return true;
}

NodeId Neighbors::leader(const NodeId &self, uint64_t now) const
{
    NodeId lowest = self;
    for (const auto &entry : entries) {
        if (active(entry, now) && entry.frame.node < lowest) {
            lowest = entry.frame.node;
        }
    }
    return lowest;
}

unsigned Neighbors::active_count(uint64_t now) const
{
    return std::count_if(entries.begin(), entries.end(), [this, now](const Neighbor &entry) {
        return active(entry, now);
    });
}

void integrate(State &state, const Command &command, float dt)
{
    state.yaw = angle(state.yaw + std::clamp(command.yaw_rate, -max_yaw_rate, max_yaw_rate) * dt);
    const float x = std::cos(state.yaw);
    const float y = std::sin(state.yaw);
    const float forward = std::clamp(command.velocity.x * x + command.velocity.y * y,
                                     0.0f, max_horizontal);
    const float previous = state.velocity.x * x + state.velocity.y * y;
    const float speed = approach(previous, forward, horizontal_acceleration * dt);
    state.velocity = {speed * x, speed * y,
                      approach(state.velocity.z, std::clamp(command.velocity.z, -max_vertical,
                                                           max_vertical), vertical_acceleration * dt)};
    state.position = add(state.position, scale(state.velocity, dt));
    bound_axis(state.position.x, state.velocity.x);
    bound_axis(state.position.y, state.velocity.y);
    bound_axis(state.position.z, state.velocity.z);
}

Command control(const State &state, const NodeId &self, const Neighbors &neighbors, uint64_t now)
{
    const NodeId leader = neighbors.leader(self, now);
    Vec3 desired{};
    if (leader == self) {
        const float phase = static_cast<float>(now % 40000) * full_turn / 40000.0f;
        const Vec3 target{50 + 12 * std::cos(phase), 50 + 12 * std::sin(phase),
                          6 + std::sin(phase)};
        desired = scale(sub(target, state.position), 0.4f);
    } else {
        Vec3 center{};
        Vec3 average_velocity{};
        Vec3 separation{};
        Vec3 leader_position{};
        unsigned count = 0;
        for (const auto &entry : neighbors.entries) {
            if (!neighbors.active(entry, now)) {
                continue;
            }
            const auto &peer = entry.frame.state;
            ++count;
            center = add(center, peer.position);
            average_velocity = add(average_velocity, peer.velocity);
            if (entry.frame.node == leader) {
                leader_position = peer.position;
            }
            const Vec3 away = sub(state.position, peer.position);
            const float distance = std::sqrt(away.x * away.x + away.y * away.y + away.z * away.z);
            if (distance > 0.01f && distance < 3.0f) {
                separation = add(separation, scale(away, (3.0f - distance) / distance));
            }
        }
        const float weight = 1.0f / count;
        desired = scale(sub(scale(center, weight), state.position), 0.20f);
        desired = add(desired, scale(scale(average_velocity, weight), 0.5f));
        desired = add(desired, scale(separation, 1.25f));
        desired = add(desired, scale(sub(leader_position, state.position), 0.30f));
    }
    float yaw_rate = 0;
    if (std::hypot(desired.x, desired.y) > 0.01f) {
        yaw_rate = std::clamp(2.0f * angle(std::atan2(desired.y, desired.x) - state.yaw),
                              -max_yaw_rate, max_yaw_rate);
    }
    return {desired, yaw_rate};
}

Packet encode(const Frame &frame)
{
    Packet packet{};
    packet[0] = protocol_version;
    packet[2] = frame.team;
    std::copy(frame.node.begin(), frame.node.end(), packet.begin() + 3);
    put(packet, 9, frame.sequence, 2);
    put(packet, 11, static_cast<uint32_t>(frame.time_ms / 1000), 4);
    put(packet, 15, static_cast<uint32_t>(frame.time_ms % 1000), 2);
    const auto &p = frame.state.position;
    const auto &v = frame.state.velocity;
    put(packet, 17, std::lround(p.x * 1000), 4);
    put(packet, 21, std::lround(p.y * 1000), 4);
    put(packet, 25, std::lround(p.z * 1000), 4);
    put(packet, 29, std::lround(v.x * 1000), 4);
    put(packet, 33, std::lround(v.y * 1000), 4);
    put(packet, 37, std::lround(v.z * 1000), 4);
    const float wrapped = frame.state.yaw < 0 ? frame.state.yaw + full_turn : frame.state.yaw;
    put(packet, 41, std::lround(wrapped * 36000 / full_turn) % 36000, 2);
    return packet;
}

bool decode(const Packet &packet, Frame &frame)
{
    const auto ms = get(packet, 15, 2);
    const auto x = get(packet, 17, 4);
    const auto y = get(packet, 21, 4);
    const auto z = get(packet, 25, 4);
    const auto heading = get(packet, 41, 2);
    if (packet[0] != protocol_version || packet[1] != 0 || ms > 999 ||
        heading >= 36000 || x > 100000 || y > 100000 || z > 100000) {
        return false;
    }
    frame.team = packet[2];
    std::copy_n(packet.begin() + 3, frame.node.size(), frame.node.begin());
    frame.sequence = get(packet, 9, 2);
    frame.time_ms = static_cast<uint64_t>(get(packet, 11, 4)) * 1000 + ms;
    frame.state.position = {x / 1000.0f, y / 1000.0f, z / 1000.0f};
    frame.state.velocity = {signed_field(packet, 29) / 1000.0f,
                            signed_field(packet, 33) / 1000.0f,
                            signed_field(packet, 37) / 1000.0f};
    frame.state.yaw = angle(heading * full_turn / 36000.0f);
    return true;
}

void id_text(const NodeId &id, char (&output)[18])
{
    std::snprintf(output, sizeof(output), "%02x:%02x:%02x:%02x:%02x:%02x",
                  id[0], id[1], id[2], id[3], id[4], id[5]);
}

int to_json(const Packet &p, char *output, size_t capacity)
{
    NodeId node{};
    std::copy_n(p.begin() + 3, node.size(), node.begin());
    char id[18];
    id_text(node, id);
    const int length = std::snprintf(
        output, capacity,
        "{\"version\":%u,\"flags\":%u,\"team_id\":%u,\"node_id\":\"%s\",\"seq\":%" PRIu32
        ",\"ts_s\":%" PRIu32 ",\"ts_ms\":%" PRIu32 ",\"x_mm\":%" PRIu32 ",\"y_mm\":%" PRIu32
        ",\"z_mm\":%" PRIu32 ",\"vx_mms\":%" PRId32 ",\"vy_mms\":%" PRId32 ",\"vz_mms\":%" PRId32
        ",\"heading_cd\":%" PRIu32 ",\"mac_tag\":\"%02x%02x%02x%02x\"}",
        p[0], p[1], p[2], id, get(p, 9, 2), get(p, 11, 4), get(p, 15, 2), get(p, 17, 4),
        get(p, 21, 4), get(p, 25, 4), signed_field(p, 29), signed_field(p, 33),
        signed_field(p, 37), get(p, 41, 2), p[43], p[44], p[45], p[46]);
    return length >= 0 && static_cast<size_t>(length) < capacity ? length : -1;
}

} // namespace swarm
