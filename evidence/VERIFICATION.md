# B node / verification record

## Historical physical logs (provided by Ted)

Real serial excerpt from the previous compatible firmware before refactoring; not a fresh test.

    TABLE,1797552156804,901506d5d380,142b2fb77d0c
    TX,1797552157743,901506d5d380,1423,OK
    RX,1797552159020,142b2fb77d0c,1518,OK
    RX,1797552160744,901506d8b0f0,1280,OK
    TABLE,1797552160806,901506d5d380,142b2fb77d0c,901506d8b0f0
    TX,1797552163273,901506d5d380,1424,OK
    RX,1797552164480,142b2fb77d0c,1519,OK
    RX,1797552166213,901506d8b0f0,1281,OK
    POS,1797552166221,901506d5d380,70.12,37.28,40.00
    PUB,1797552166225,195,ACCEPTED
    TASK,physics=4876,control=976,radio=19297,telemetry=196,jitter_us=8

- B TX seq 1423 to 1424 separated by 5,530 ms.
- A and C both received and accepted; TABLE expands from one to two neighbours.
- 8 µs jitter is a single recent period sample, insufficient to describe a distribution.
- PUB ACCEPTED is local MQTT API status.

## Current final refactor

The new code has not been automatically flashed. Three-board live interoperability, leader-off/rejoin, C reboot, actual broker delivery, approved adversarial demonstration, latency distribution, minimum separation and energy remain for real measurement.

### Host and embedded compile checks (2026-12-18)

- PASS, host GCC: production pack_state/accept_packet/elect/expire_neighbors, 47-byte known fixture, big-endian layout, signed body velocity, lower 32-bit tag, accepted state, duplicate rejection without refresh, expiry and stale rejoin. Host cryptographic backend is a fixed-fixture shim.
- PASS, ESP-IDF 6.1 offline config: build completed, app image 0x43b70 bytes (74% partition free).
- PASS, ESP-IDF 6.1 compile-only online config: build completed, app image 0xd8460 bytes (16% partition free); LoRa, MQTT and PSA-CMAC linked. Temporary non-production credentials were used only for compilation. No flash, network connection or real attack test was performed.
- ESP-IDF 5.5.5 is the baseline toolchain; this session had 6.1 available and did not independently build 5.5.5.
