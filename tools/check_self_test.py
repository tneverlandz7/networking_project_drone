"""Capture and check the COM-port evidence for the single-board firmware."""

import argparse
import json
from pathlib import Path
import re
import struct
import time


FIXTURE_KEY = b"COMP0221-LOCAL-1"
TOPIC = "COMP0221/swarm/0/state"
TEAM = 7
WIRE = struct.Struct(">BBB6sHIHIIIiiiH")


def capture(port_name, target, seconds):
    import serial

    with serial.Serial(port=None, baudrate=115200, timeout=0.5) as port:
        port.port = port_name
        port.dtr = False
        port.rts = False
        port.open()
        port.reset_input_buffer()
        port.rts = True
        time.sleep(0.1)
        port.rts = False
        end = time.monotonic() + seconds
        target.parent.mkdir(parents=True, exist_ok=True)
        with target.open("w", encoding="utf-8", newline="\n") as output:
            while time.monotonic() < end:
                line = port.readline().decode("utf-8", errors="replace").rstrip()
                if line:
                    output.write(line + "\n")
                    output.flush()


def validate_payload(message):
    from cryptography.hazmat.primitives.cmac import CMAC
    from cryptography.hazmat.primitives.ciphers.algorithms import AES

    body = WIRE.pack(
        message["version"], message["flags"], message["team_id"],
        bytes.fromhex(message["node_id"].replace(":", "")), message["seq"],
        message["ts_s"], message["ts_ms"], message["x_mm"], message["y_mm"],
        message["z_mm"], message["vx_mms"], message["vy_mms"],
        message["vz_mms"], message["heading_cd"],
    )
    cmac = CMAC(AES(FIXTURE_KEY))
    cmac.update(body)
    assert cmac.finalize()[-4:].hex() == message["mac_tag"], "CMAC mismatch"
    assert message["team_id"] == TEAM
    assert all(0 <= message[axis] <= 100000 for axis in ("x_mm", "y_mm", "z_mm"))


def check(log):
    assert re.search(rf"BOOT mode=self-test team={TEAM} lora_tx=disabled\b", log)
    assert "PHYSICS_CHECK" in log and "result=PASS" in log
    assert "RADIO_READY sx1276" in log, "SX1276 could not enter receive mode"
    assert "MQTT_CONNECTED topic=" + TOPIC in log
    assert not re.search(r"Guru Meditation|panic'ed|assert failed|abort\(\)", log)
    for peer in ("01", "02"):
        assert "RX_VERIFIED source=local node=02:00:00:00:00:" + peer in log
    leaders = re.findall(r"LEADER node=02:00:00:00:00:(\d\d)", log)
    expected = ["01", "02", "03", "01"]
    assert any(leaders[i:i + len(expected)] == expected for i in range(len(leaders))), leaders

    data = re.findall(r"\((\d+)\) mqtt_test: BROKER_RX count=(\d+) topic="
                      + re.escape(TOPIC) + r" payload=(\{[^\n]+\})", log)
    messages = [json.loads(payload) for _, _, payload in data]
    assert len(messages) >= 4, "insufficient loopback MQTT samples"
    for message in messages:
        validate_payload(message)
    assert len({message["x_mm"] for message in messages}) > 1
    assert len({message["y_mm"] for message in messages}) > 1
    assert len({message["z_mm"] for message in messages}) > 1
    assert all(a["seq"] < b["seq"] for a, b in zip(messages, messages[1:]))
    duration = (int(data[-1][0]) - int(data[0][0])) / 1000
    rate = (int(data[-1][1]) - int(data[0][1])) / duration
    assert 1.8 <= rate <= 2.2, f"expected 2 Hz at receiver, observed {rate:.2f} Hz"

    timing = [tuple(map(int, m)) for m in re.findall(
        r"PHYSICS_50HZ samples=(\d+) min_us=(\d+) mean_us=(\d+) max_us=(\d+)", log
    )]
    assert len(timing) >= 15, "insufficient physics timing data"
    assert all(n == 50 and low <= mean <= high for n, low, mean, high in timing)
    periods = sum(n for n, _, _, _ in timing)
    average = sum(n * mean for n, _, mean, _ in timing) / periods
    print(f"Team {TEAM}, verified leader changes: {' -> '.join(leaders)}")
    print(f"MQTT loopback received at least {data[-1][1]} messages at {rate:.2f} Hz; "
          f"independently authenticated {len(messages)} logged payloads")
    print(f"{periods} periods: min {min(row[1] for row in timing)} us, "
          f"mean {average:.1f} us, max {max(row[3] for row in timing)} us")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("log", type=Path)
    parser.add_argument("--capture", metavar="COM_PORT")
    parser.add_argument("--seconds", type=float, default=24)
    args = parser.parse_args()
    if args.capture:
        capture(args.capture, args.log, args.seconds)
    check(args.log.read_text(encoding="utf-8"))
