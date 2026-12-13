#include "../main/swarm.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace swarm;

int main()
{
    State state{};
    state.position = {10, 10, 10};
    state.velocity = {0.025f, 0, -0.10f};
    for (int i = 0; i < 500; ++i) {
        integrate(state, {{0.025f, 0, -0.10f}, 0}, 0.02f);
    }
    assert(std::abs(state.position.x - 10.25f) < 0.002f);
    assert(std::abs(state.position.z - 9.0f) < 0.002f);
    state.position = {99.99f, 10, 0.001f};
    state.velocity = {3, 0, -1};
    integrate(state, {{3, 0, -1}, 0}, 0.02f);
    assert(state.position.x == 100 && state.velocity.x == 0);
    assert(state.position.z == 0 && state.velocity.z == 0);
    state.yaw = 3.14f;
    integrate(state, {{0, 0, 0}, 1}, 0.02f);
    assert(state.yaw < -3.10f && state.yaw > -3.15f);

    const NodeId a{2, 0, 0, 0, 0, 1};
    const NodeId b{2, 0, 0, 0, 0, 2};
    const NodeId self{2, 0, 0, 0, 0, 3};
    Neighbors peers{};
    peers.timeout_ms = 100;
    Frame frame{a, State{}, 1234000, 65535, 7};
    frame.state.velocity.x = -0.025f;
    auto wire = encode(frame);
    assert(wire.size() == 47);
    assert(wire[9] == 0xff && wire[10] == 0xff);
    Frame decoded{};
    assert(decode(wire, decoded));
    assert(decoded.time_ms == frame.time_ms && decoded.sequence == frame.sequence);
    assert(decoded.node == a && decoded.state.velocity.x == frame.state.velocity.x);
    char json[384];
    assert(to_json(wire, json, sizeof(json)) > 0);
    assert(std::strstr(json, "\"vx_mms\":-25"));
    wire[16] = 0xff;
    wire[15] = 0xff;
    assert(!decode(wire, decoded));

    assert(peers.accept(frame, 10));
    assert(!peers.accept(frame, 20));
    assert(!peers.accept({a, State{}, frame.time_ms - 1, 0, 7}, 20));
    assert(peers.accept({a, State{}, frame.time_ms + 1, 0, 7}, 20));
    assert(peers.accept({b, State{}, frame.time_ms + 5, 12, 7}, 80));
    assert(peers.leader(self, 100) == a);
    assert(peers.leader(self, 130) == b);
    assert(peers.leader(self, 180) == self);
    assert(!peers.accept({a, State{}, frame.time_ms + 1, 0, 7}, 200));
    assert(peers.accept({a, State{}, frame.time_ms + 200, 1, 7}, 200));
    assert(peers.leader(self, 200) == a);
    std::puts("PASS physics integration, bounds, yaw wrap, 47-byte codec, sequence rollover, expiry and leader recovery");
}
