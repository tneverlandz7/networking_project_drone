# Measuring MQTT at the receiver

A telemetry task scheduled every 500 milliseconds sounds like a 2 Hz publisher. What the visualiser actually sees depends on the messages reaching its receiver. That distinction shaped the Team 7 bench test on a single LILYGO ESP32. The firmware ran the physics, swarm control, radio and telemetry tasks together. The MQTT client sent signed state messages over TCP to a test receiver on the same board, so the serial output could show both the values being generated and the messages the receiver actually counted.

The receiver logged its first publication at 0.973 seconds after boot and its fortieth at 20.472 seconds. There are 39 intervals between those two observations. Dividing 39 by 19.499 seconds gives 2.00 Hz at the receiver. The log kept six complete JSON payloads. An independent checker rebuilt the packet bytes from those JSON fields and verified all six authentication tags. Together, those checks showed that messages arrived at the expected rate and that their contents still matched the bytes covered by the tag.

The physics task also reported 1,150 intervals while the test was running. The mean was close to 20 milliseconds and the shortest and longest intervals were 19.005 and 20.995 milliseconds. The logs contain summaries in sets of 50, so they show the spread within the observed run. Finding the cause of an unusually short or long interval would require a finer trace.

The team then shared a three-board radio diagnostic. Each board reported three successful sends and three receives from each peer. That puts a useful hardware check alongside the receiver-rate baseline. The next comparison uses the normal firmware and an independent subscription on the course network. At rehearsal, B stays online while A powers off and C later reboots. Pairing B's radio log with the MQTT capture will show when a node reappears in the neighbour table and when its telemetry reaches the visualiser. The group outcome is still pending. A single time-marked excerpt from each side will be more informative for this comparison than another average alone.

[Single-board evidence](evidence/SWARM_SELF_TEST.md) · [Raw COM6 serial trace](evidence/COM6-swarm-self-test.log) · [Three-board evidence plan](REHEARSAL.md)

*Review draft prepared with Codex from the repository's measured trace. The published course reflection should be checked, adapted and acknowledged by the student.*
