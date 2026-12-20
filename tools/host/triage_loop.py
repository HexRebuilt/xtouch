#!/usr/bin/env python3
"""The red/green signal for the deaf-device bug.

One command: the device is reset, the serial is listened for ninety seconds,
and the verdict is said on the exact symptom — the reports of the printer
arriving, or not arriving.

GREEN: the device read five or more reports within a minute of the
       connection, and the last of them is no more than fifteen seconds old
       at the end of the listen. The printer speaks and the device hears it.

RED:   fewer reports, or the reports stop while the listen goes on. The
       device is deaf: the status of the printer dies on the screen and the
       page of the setup dies on the network.

The firmware that is listened for must carry XTOUCH_MQTT_TRACE (the reading
of the messages of the printer is said out loud, line by line — the verdict
counts those lines).

Usage: triage_loop.py [--seconds 90] [--port /dev/cu.usbserial-2140]
Exit:  0 = GREEN, 1 = RED, 2 = the device never connected (a third failure).
"""

import argparse
import re
import subprocess
import sys
import os

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PY = os.path.expanduser("~/.platformio/penv/bin/python")
WATCH = os.path.join(REPO, "tools", "host", "reset_watch2.py")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=int, default=90)
    ap.add_argument("--port", default="/dev/cu.usbserial-2140")
    ap.add_argument("--log", default=os.path.join(REPO, ".out", "device", "triage-loop.log"))
    args = ap.parse_args()

    if os.path.exists(args.log):
        os.remove(args.log)

    proc = subprocess.run(
        [PY, WATCH, args.log, str(args.seconds), "--baud", "115200"],
        cwd=REPO, capture_output=True, text=True,
    )
    if proc.returncode != 0:
        print(f"the listen failed: {proc.stderr.strip()[:200]}")
        return 2

    lines = open(args.log, encoding="utf-8", errors="replace").read().splitlines()

    def at(line):
        m = re.match(r"\s*([0-9.]+) \|", line)
        return float(m.group(1)) if m else None

    connected = [at(l) for l in lines if "---- CONNECTED ----" in l]
    connected = [t for t in connected if t is not None]
    pushes = [at(l) for l in lines if "ProcessPushStatus" in l]
    pushes = [t for t in pushes if t is not None]

    end = max((at(l) for l in lines if at(l) is not None), default=0.0)

    print(f"the listen ran to {end:.0f} s")
    print(f"connections made: {len(connected)} at {[round(t,1) for t in connected]}")
    print(f"reports read: {len(pushes)}")

    if not connected:
        print("RED (a third failure): the device never made the connection")
        return 2

    t0 = connected[0]
    first_minute = [t for t in pushes if t <= t0 + 60]
    last_push = pushes[-1] if pushes else None

    green = len(first_minute) >= 5 and last_push is not None and (end - last_push) <= 15

    if pushes:
        print(f"first report at {pushes[0]-t0:+.1f} s, last at {pushes[-1]-t0:+.1f} s "
              f"({end - pushes[-1]:.1f} s before the end of the listen)")
    print(f"reports in the first minute: {len(first_minute)}")

    if green:
        print("GREEN: the printer speaks and the device hears it")
        return 0

    print("RED: the device is deaf — this is the bug")
    return 1


if __name__ == "__main__":
    sys.exit(main())