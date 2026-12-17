# ESP32 swarm integration and rehearsal

**COMP0221 Coursework 1 · Team 7 · Technical working report**
LILYGO ESP32-PICO-D4 · COM6 evidence 13 December 2026 · Team diagnostics 17 December 2026

## Abstract

The firmware separates 3D motion, swarm control, LoRa I/O and MQTT into four FreeRTOS tasks. Across 1,150 COM6 physics intervals, the mean period was 19.9999 ms, with observed bounds of 19.005 and 20.995 ms. The single-board receiver measured 2 Hz MQTT, and all six retained payloads passed an independent CMAC check. A separate group diagnostic recorded three successful transmissions per board and three verified receives per directed peer link. The rehearsal now needs to measure the three normal CW1 applications on the course network.

## 1. Task and motion design

| Task | Rate or trigger | Priority | Data passed |
| --- | --- | --- | --- |
| Physics | 20 ms, 50 Hz | 5 | Reads the latest control command and publishes XYZ, velocity and yaw. |
| Swarm control | 100 ms, 10 Hz | 4 | Reads state and a neighbour snapshot and publishes a command. |
| LoRa I/O | 10 ms poll with separate transmit schedule | 3 | Checks received packets, maintains neighbour records and publishes a snapshot. |
| MQTT telemetry | 500 ms, 2 Hz | 2 | Reads the latest state and publishes signed JSON. |

Single-slot FreeRTOS queues pass the current command, state, neighbour snapshot and timing summary. The physics task uses a fixed 20 ms release interval and zero-wait queue access. The main task prints timing summaries, and the I/O tasks handle networking. Using the most recent snapshot keeps the physics task independent of the radio period. It also means control can use ageing remote state between successful packets.

The simulated position is bounded to a 100 m cube. The horizontal velocity follows yaw, with speed capped at 3 m/s and forward acceleration capped at 2 m/s². Vertical speed and acceleration are capped at 1 m/s and 1 m/s². Yaw is limited to 1.5 rad/s and wraps continuously. An axis's outward velocity is cleared when it hits a boundary. With a straight-ahead velocity of 25 mm/s, each 20 ms step is only 0.5 mm, so the state retains fractional position internally until packet encoding.

## 2. Neighbours, election and communication

The node selects the smallest ID among itself and its active neighbours. A leader tracks an orbiting target with a varying altitude. Followers combine cohesion, alignment, separation and attraction to the selected leader. Each node has its own reception history, so agreement time on physical boards depends on peer visibility, packet loss and expiry.

The 47-byte LoRa frame contains 43 bytes of big-endian state and a 4-byte AES-128 CMAC tag. The receiver checks the framing, team, timestamp window, tag and per-sender sequence before updating the table. Live mode reserves sequence numbers ahead in NVS, in blocks of 32, to avoid reusing a recently issued sequence after a restart. The truncated tag trades airtime against authentication strength. The tag authenticates possession of the shared team key. The timestamp and sequence checks establish freshness. The MQTT publisher uses the course field names and publishes to `COMP0221/swarm/0/state`.

<!-- pagebreak -->

## 3. Method and measured results

The test ran on one LILYGO after flashing the self-test build. Physical radio transmission was disabled. The SX1276 was initialised in receive mode. Two timed packet sources generated signed state in memory and sent it through the firmware's normal validation and neighbour-table path. The ESP-MQTT client connected by TCP to the board-local MQTT receiver. Serial timestamps are milliseconds since boot. Payload timestamps use the fixture's synthetic clock. The measurements below come from the raw COM6 log [1], checked using the repository verifier [2].

| Check | Evidence from the run |
| --- | --- |
| 3D displacement | The fixed-velocity 10-second check passed with 250 mm horizontal and 1,000 mm vertical displacement. X, Y and Z also changed across captured MQTT samples. |
| Physics timing | 23 windows × 50 intervals = 1,150 intervals. Minimum 19.005 ms, mean 19.9999 ms from the logged window means, maximum 20.995 ms. |
| Radio initialisation | SX1276 reported RX ready at 868.5 MHz, BW 125 kHz, SF9 and CR 4/7. The driver reported a 399 ms time on air for the 47-byte format. This is a driver calculation. |
| Accepted neighbours | IDs ending 01 and 02 each produced `RX_VERIFIED source=local`. The table reached two active entries and changed as the sources went silent and returned. |
| MQTT at the receiver | Publish 1 arrived at 0.973 s and publish 40 at 20.472 s. The receiver rate was 39 / 19.499 s = 2.00 Hz. Six full logged payloads passed independent CMAC verification. |

<!-- timing-figure -->

**Figure 1.** Minimum and maximum period deviations within each 50-interval window. The largest observed magnitude was 0.995 ms in window 9. A bound on release latency or execution time would require deadline and runtime measurements. The cause of the wider ninth window remains open.

### Election timeline from the first fixture cycle

| Event | Time since boot | Interpretation |
| --- | --- | --- |
| A (01) first elected | 0.556 s | Both simulated neighbours were active and A had the lowest ID. |
| A last received before B takes over | 3.509 s → 5.056 s | 1.547 s from A's last verified receive to B selection. |
| B last received before self election | 6.525 s → 8.056 s | 1.531 s from B's last verified receive to local leadership. |
| A verified again and re-elected | 9.028 s → 9.055 s | 27 ms from verified return to selection on the same board. |

<!-- pagebreak -->

## 4. Three-board diagnostic and rehearsal configuration

The A, B and C kits contain byte-identical diagnostic source. Their normal-application excerpts showed different failure points. A was logging local fixture traffic, B showed no verified RX and MQTT offline, and C logged a CMAC rejection. In the group's later RAM-only hardware run, each board sent 3/3 and received 3/3 from each peer [4]. The three logs thus contain nine diagnostic sends and 18 directed receive opportunities. The diagnostic used a separate frame format and sync word. Six retained COM6 MQTT payloads also passed the kit's offline visualiser schema and topic checks. Course broker delivery and visualiser behaviour still need a live run.

The rehearsal preset compiled with the agreed SF7, BW 250 kHz, CR 4/5, 5 dBm and sync word 0x12 settings at 868.3 MHz. The course NTP server and MQTT broker are configured together. The scheduler uses the larger of 10 s and 100 times estimated airtime, then adds random spacing after a transmit attempt. The diagnostic reported 47 ms at its PHY settings. A 10 s minimum in the live application would give a 35 s expiry. Record the actual `RADIO_READY` and `RADIO_SCHEDULE` from the rehearsal. The 399 ms and 1.5 s values recorded earlier describe the COM6 self-test's PHY and simulated neighbour expiry respectively.

| Pending measurement | Evidence to collect with the group |
| --- | --- |
| Physical LoRa delivery and neighbour availability | Match each sender's attempted and successful `LORA_TX` messages with each receiver's verified `source=lora` messages over a common time window. Record per-direction counts and use successful sends as the delivery denominator. |
| Course Wi-Fi, NTP and MQTT broker | Capture `NTP_SYNC` and `MQTT_CONNECTED` from every board, then record correct IDs and changing 3D state on the course visualiser. Campus network and broker timings remain pending. |
| Live leader loss, follower reboot and formation stability | Record the shutdown time, last verified packets, last board to elect the replacement, two nodes rejoining and the old leader resuming. Align real-node samples to calculate follower-to-leader distances and minimum pairwise separation with a stated timestamp tolerance. |
| Timing under live load and energy | Repeat timing measurements during normal physical operation. Record release timestamps and execution time separately if making latency claims. Measure input voltage and current over representative runs and integrate power over time. |
| Approved security evaluation | Document the group's separately conducted experiment and the defender observations, including start, stop, recovery and the effect on delivery, timing or formation. This run checked valid-message authentication. Adversarial results remain pending. |

During rehearsal A powers down while B and C remain online. B and C both record when they choose B. A is then powered up while C reboots. B's continuous trace and the independent MQTT capture provide aligned evidence of both neighbours returning and the group selecting A again. The capture checklist is in `REHEARSAL.md`.

## References and provenance

[1] Team 7, COM6 single-board serial trace, 13 December 2026. Repository file `evidence/COM6-swarm-self-test.log`.

[2] Team 7 repository, tested firmware source `bc18c16`, with the host test and serial verifier in `tools/`.

[3] COMP0221 Coursework 1 brief, version 1.0, pp. 2–7. COMP0221 Week 10 Lab, version 1.0, pp. 1–4.

[4] Group diagnostic handoff, 17 December 2026. A/B/C RAM link samples and bench instructions, supplied for group review.

This is a review draft. Codex assisted with firmware implementation, test execution, log analysis and drafting. The coursework brief requires the student to verify the evidence, carry out the outstanding experiments and acknowledge the actual use of AI in their own submission.
