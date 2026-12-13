# Measuring MQTT at the receiver

A telemetry task scheduled every 500 milliseconds sounds like a 2 Hz publisher. What the visualiser actually sees depends on the messages reaching its receiver. That distinction shaped the Team 7 bench test on a single LILYGO ESP32. The firmware ran the physics, swarm control, radio and telemetry tasks together. The MQTT client sent signed state messages over TCP to a test receiver on the same board, so the serial output could show both the values being generated and the messages the receiver actually counted.

The receiver logged its first publication at 0.973 seconds after boot and its fortieth at 20.472 seconds. There are 39 intervals between those two observations. Dividing 39 by 19.499 seconds gives 2.00 Hz at the receiver. The log kept six complete JSON payloads. An independent checker rebuilt the packet bytes from those JSON fields and verified all six authentication tags. Together, those checks showed that messages arrived at the expected rate and that their contents still matched the bytes covered by the tag.

The physics task also reported 1,150 intervals while the test was running. The mean was close to 20 milliseconds and the shortest and longest intervals were 19.005 and 20.995 milliseconds. The logs contain summaries in sets of 50, so they show the spread within the observed run. Finding the cause of an unusually short or long interval would require a finer trace.

The useful result is a baseline with two distinct measurements. The receiver saw the expected message rate, and the board continued to update motion near its scheduled rate at the same time. The next comparison is to repeat those measurements using the course broker and physically separate radios. Logging arrival times at an independent receiver, alongside the board's own records, would show how much delivery time and loss change when the network is part of the test.

[Single-board evidence](evidence/SWARM_SELF_TEST.md) · [Raw COM6 serial trace](evidence/COM6-swarm-self-test.log)

*Review draft prepared with Codex from the repository's measured trace. The published course reflection should be checked, adapted and acknowledged by the student.*
