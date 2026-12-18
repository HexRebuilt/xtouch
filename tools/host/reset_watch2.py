#!/usr/bin/env python3
"""Reset the device and capture what it says, with the time of every line.

The log is written in the work folder of the project (.out/device), so that a
power cut does not take the story of the device with it.
"""
import os
import sys
import time

import serial

PORT = "/dev/cu.usbserial-2140"

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_LOG = os.path.join(ROOT, ".out", "device", "serial.log")


def main():
    log = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_LOG
    seconds = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    reset = "--no-reset" not in sys.argv

    # The speed of the line of the serial port.
    #
    # The build that writes the screen of the device to the serial port talks
    # much faster: a whole screen of the device is a lot of characters.
    baud = 115200

    if "--baud" in sys.argv:
        baud = int(sys.argv[sys.argv.index("--baud") + 1])

    os.makedirs(os.path.dirname(os.path.abspath(log)), exist_ok=True)

    ser = serial.Serial(PORT, baud, timeout=0.2)

    ser.setDTR(False)
    ser.setRTS(False)
    time.sleep(0.05)

    if reset:
        ser.setDTR(False)
        ser.setRTS(True)
        time.sleep(0.12)
        ser.setRTS(False)
        time.sleep(0.05)

    start = time.time()
    end = start + seconds

    # The log is read in pieces, and not one line at a time.
    #
    # The reading of one line at a time reads **one byte** per call of the
    # system, and the device writes the picture of its screen in one long
    # burst: the driver of the line then throws away what the machine did not
    # take in time, and the log loses the ends of the lines. The reading in
    # pieces takes the line in one go.
    buffer = b""

    with open(log, "w") as out:
        while time.time() < end:
            try:
                waiting = ser.in_waiting
                chunk = ser.read(waiting if waiting > 0 else 4096)
            except Exception:
                continue

            if not chunk:
                continue

            buffer += chunk

            while b"\n" in buffer:
                line, buffer = buffer.split(b"\n", 1)
                text = line.decode("utf-8", "replace").rstrip("\r")
                stamp = "%7.1f" % (time.time() - start)
                out.write(stamp + " | " + text + "\n")

            out.flush()

        if buffer:
            text = buffer.decode("utf-8", "replace").rstrip("\r")
            stamp = "%7.1f" % (time.time() - start)
            out.write(stamp + " | " + text + "\n")
            out.flush()

    ser.close()
    print("EXIT=0")


if __name__ == "__main__":
    main()
