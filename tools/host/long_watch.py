#!/usr/bin/env python3
"""The long watch: the device is listened for hours, and its health is said
every five minutes, so a stuck device is named instead of guessed.

The watch listens on the serial without touching the device (no reset),
writes every line with the hour of it, and every five minutes says the
health of the window: the connections made, the tries failed, the quiets,
the heals, the restarts, and the verdict — HEALTHY, STUCK-NO-CONNECT (the
device made no connection for ten minutes), RESTART-LOOP (three restarts
in the window), or HEAL-THRASH (three heals in the window).

Every half hour the bridge is watched from the computer for a minute (the
observer runs beside the listen, and its own log says whether the bridge
pushed while the device starved).

At the end of the hours, the summary is said: the cycles, the dead times,
the restarts, and the verdicts of every window.

Usage: long_watch.py [--hours 4.5] [--health-every 300]
"""

import argparse
import os
import re
import subprocess
import sys
import time
from datetime import datetime

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))


class Stats:
    def __init__(self):
        self.connected = 0
        self.failed = 0
        self.quiet = 0
        self.heal = 0
        self.restarts = 0
        self.reads = 0
        self.rejoin = 0
        self.heap_free = 0
        self.heap_max = 0

    def note(self, line):
        if "---- CONNECTED ----" in line:
            self.connected += 1
        if "CONNECTION FAIL" in line:
            self.failed += 1
        if "The printer is quiet" in line:
            self.quiet += 1
        if "[XTouch][Link]" in line:
            self.heal += 1
        if line.startswith("rst:0x") or "(SW_CPU_RESET)" in line or "(POWERON_RESET)" in line:
            self.restarts += 1
        if "the reading of the printer took" in line:
            self.reads += 1
        if "back on the network" in line:
            self.rejoin += 1
        m = re.search(r"the chip has (\d+) bytes free and (\d+) in one piece", line)
        if m:
            self.heap_free = int(m.group(1))
            self.heap_max = int(m.group(2))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--hours", type=float, default=4.5)
    ap.add_argument("--port", default="/dev/cu.usbserial-2140")
    ap.add_argument("--log", default=os.path.join(REPO, ".out", "device", "long-watch.log"))
    ap.add_argument("--observer-log", default=os.path.join(REPO, ".out", "device", "long-watch-observer.log"))
    ap.add_argument("--health-every", type=int, default=300)
    ap.add_argument("--observer-every", type=int, default=1800)
    ap.add_argument("--observer-seconds", type=int, default=60)
    ap.add_argument("--pass", dest="code", default="37262189")
    args = ap.parse_args()

    import serial

    log = open(args.log, "a", buffering=1)

    def say(text):
        stamp = datetime.now().strftime("%H:%M:%S")
        line = f"[{stamp}] {text}"
        log.write(line + "\n")
        print(line, flush=True)

    say(f"the long watch begins: {args.hours} hours, health every {args.health_every} s")

    # The serial is opened without the reset of the device: the watch listens,
    # it does not wake.
    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = 115200
    ser.timeout = 1
    ser.dtr = False
    ser.rts = False
    try:
        ser.open()
    except Exception as e:
        say(f"the serial could not be opened: {e}")
        return 2

    t_end = time.time() + args.hours * 3600
    window_start = time.time()
    stats = Stats()
    last_health = time.time()
    last_observer = time.time()
    last_connected = time.time()
    last_connected_ever = time.time()
    max_dead_gap = 0.0
    dead_since = None
    totals = Stats()
    verdicts = []
    ser_errors = 0

    try:
        while time.time() < t_end:
            try:
                data = ser.readline()
            except Exception as e:
                ser_errors += 1
                say(f"SERIAL ERROR ({ser_errors}): {e}; opening again")
                time.sleep(5)
                try:
                    ser.close()
                except Exception:
                    pass
                try:
                    ser = serial.Serial()
                    ser.port = args.port
                    ser.baudrate = 115200
                    ser.timeout = 1
                    ser.dtr = False
                    ser.rts = False
                    ser.open()
                except Exception as e2:
                    say(f"the serial could not be opened again: {e2}")
                    time.sleep(10)
                continue

            if data:
                line = data.decode("utf-8", "replace").strip()
                if line:
                    log.write(f"[{datetime.now().strftime('%H:%M:%S')}] {line}\n")
                    stats.note(line)
                    totals.note(line)
                    if "---- CONNECTED ----" in line:
                        now = time.time()
                        if dead_since is not None:
                            gap = now - dead_since
                            if gap > max_dead_gap:
                                max_dead_gap = gap
                            dead_since = None
                        last_connected = now
                        last_connected_ever = now
                    if ("The printer is quiet" in line or "CONNECTION FAIL" in line) and dead_since is None:
                        dead_since = time.time()

            now = time.time()

            # The observer of the bridge runs beside the listen, and its own
            # log says whether the bridge pushed while the device starved.
            if now - last_observer >= args.observer_every:
                last_observer = now
                ob = subprocess.Popen(
                    [sys.executable, os.path.join(HERE, "bridge_observe.py"),
                     str(args.observer_seconds), "--pass", args.code],
                    stdout=open(args.observer_log, "a"), stderr=subprocess.STDOUT,
                    cwd=REPO)
                say(f"the observer of the bridge runs for {args.observer_seconds} s (pid {ob.pid})")

            if now - last_health >= args.health_every:
                last_health = now
                window = int(now - window_start)
                window_start = now
                connected_age = int(now - last_connected)
                verdict = "HEALTHY"
                if connected_age > 600:
                    verdict = f"STUCK-NO-CONNECT ({connected_age} s)"
                elif stats.restarts >= 3:
                    verdict = f"RESTART-LOOP ({stats.restarts})"
                elif stats.heal >= 3:
                    verdict = f"HEAL-THRASH ({stats.heal})"
                verdicts.append((datetime.now().strftime("%H:%M"), verdict))
                say(f"HEALTH window={window}s connected={stats.connected} failed={stats.failed} "
                    f"quiet={stats.quiet} heal={stats.heal} restarts={stats.restarts} "
                    f"reads={stats.reads} rejoin={stats.rejoin} "
                    f"heap={stats.heap_free}/{stats.heap_max} "
                    f"connected_age={connected_age}s verdict={verdict}")
                stats = Stats()
    except KeyboardInterrupt:
        say("the watch was stopped by the hand")
    finally:
        try:
            ser.close()
        except Exception:
            pass

    say("=== THE SUMMARY OF THE LONG WATCH ===")
    say(f"hours watched: {args.hours}")
    say(f"connections: {totals.connected}, failed tries: {totals.failed}, quiets: {totals.quiet}")
    say(f"heals: {totals.heal}, restarts: {totals.restarts}, rejoins: {totals.rejoin}")
    say(f"longest dead gap: {max_dead_gap:.0f} s")
    say(f"serial errors: {ser_errors}")
    stuck = [v for v in verdicts if v[1] != "HEALTHY"]
    say(f"windows: {len(verdicts)}, not healthy: {len(stuck)}")
    for stamp, v in stuck[-20:]:
        say(f"  {stamp}: {v}")
    say("=== THE END OF THE WATCH ===")
    return 0


if __name__ == "__main__":
    sys.exit(main())