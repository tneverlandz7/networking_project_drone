# COMP0221 CW1 · Ted / B node

ESP32 + LILYGO LoRa32, distributed simulated 3D swarm. The latest 531-line CW1_Study code supplied by Ted is the baseline. Its flight algorithm and shared wire contract have been retained and organized into small modules. Superseded C++ prototypes, old report/blog drafts and stale archives have been removed from the current tree; earlier commits preserve them.

## Demo and study

- [现场操作顺序和截图清单](docs/DEMO.md)
- [中英文 Demo 问答和源码定位](docs/DEMO_QA.md)
- [详细中文源码讲解 PDF](output/pdf/CW1_CODE_GUIDE.pdf)
- [B 板历史实测和验证状态](evidence/VERIFICATION.md)

## Interface contract

| Contract | Value |
|---|---|
| Node identity | Full eFuse MAC; Ted/B = 901506d5d380 |
| Team | Edit main/main.c; 187 practice; 0–19 allocated exclusively for demo |
| Channel | 868.3 MHz practice; 868.5 MHz assigned demo |
| PHY | SF7, BW250 kHz, CR4/5, preamble 8, sync 0x12, +5 dBm |
| State | 47 bytes; 43 authenticated bytes + last four bytes of AES-128-CMAC |
| Numeric | Big endian; mm, mm/s, centidegrees; existing body-frame velocity convention |
| MQTT | COMP0221/swarm/0/state, same JSON fields, QoS 0, retain false, 2 Hz |
| Neighbour lifetime | 17 seconds since last valid packet; UTC acceptance window ±2 seconds |
| Logs | Existing BOOT/TASK/POS/PUB/TX/RX/GONE/TABLE/SWARM/LEADER; additive SECURITY every 10 s |

## Build

Original class toolchain ESP-IDF 5.5.5; local compatible ESP-IDF 6.1 build path is provided. Components RadioLib 7.3.0, board_radio and lab_net are copied unchanged from the supplied project.

Copy main/secrets.example.h to main/secrets.h if absent. Set Wi-Fi and approved team key only in that private copy, ignored by Git. Empty Wi-Fi enables offline flight simulation. Set the assigned group in main/main.c:5; practice uses 187 or the group's agreed testing ID >=20.

Open PowerShell from the project directory. Connect the LILYGO with antenna fitted, check the COM port, then run:

    Set-ExecutionPolicy -Scope Process Bypass -Force
    . "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
    idf.py --version
    idf.py -B build-final -p COM8 build flash monitor

COM8 is Ted's earlier observed port. Use a fresh -B directory after relocating a checkout.

## Source structure

| Module | Responsibility |
|---|---|
| main.c | Identity, startup, queue allocation, configuration, priorities |
| cw1_config.h / state.h / runtime.h | Rates, shared state types, IPC and tasks |
| flight.c | Physics, control, leader trajectory and follower separation |
| protocol.h / protocol.c | Packed schema, transforms, big endian, CMAC |
| neighbors.c | Validation, freshness, table expiry and local election |
| radio_task.c | LoRa owner, NVS sequence blocks, TX/RX and diagnostic logs |
| telemetry.c | Instructor MQTT JSON, position and task counters |
| components/ | Original hardware, networking and RadioLib adapters |

Organization references consulted: [FreeRTOS kernel source layout](https://github.com/FreeRTOS/FreeRTOS-Kernel/blob/main/CMakeLists.txt), [Zephyr service boundaries](https://github.com/zephyrproject-rtos/zephyr/blob/main/doc/introduction/index.rst), [ESP-IDF examples](https://github.com/espressif/esp-idf/blob/master/examples/README.md). Their modular patterns informed the organization; no code was copied from these references.

## Regression

With GCC and Python installed, run python tests/test_compat.py. It verifies the exact original wire bytes and tag truncation against a known public fixture, plus local table semantics through production C functions using host shims. The actual ESP-IDF build checks the real embedded dependencies.

## Coursework authorship

Category 2 permits assistive use. AI was used for mechanical restructuring, explanations, a small defensive observability/stale-state change and validation assistance. Ted must review, understand, personally test and acknowledge that assistance. Record actual experimental evidence and personal experience, and use the student-authored pretested adversarial activity required by Lab 10.
