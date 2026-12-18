#!/usr/bin/env python3
"""Reset the device and capture what it says on the serial port."""
import sys
import time

import serial

PORT = "/dev/cu.usbserial-2140"


def main():
    log = sys.argv[1] if len(sys.argv) > 1 else "/tmp/xt/serial.log"
    seconds = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    reset = "--no-reset" not in sys.argv

    ser = serial.Serial(PORT, 115200, timeout=0.2)

    # The line of the reset of the chip is the one of the port: the chip is
    # reset while the port is opened, so the two lines are let go first.
    ser.setDTR(False)
    ser.setRTS(False)
    time.sleep(0.05)

    if reset:
        # DTR/RTS pulse = reset of the ESP32.
        ser.setDTR(False)
        ser.setRTS(True)
        time.sleep(0.12)
        ser.setRTS(False)
        time.sleep(0.05)

    end = time.time() + seconds
    with open(log, "w") as out:
        while time.time() < end:
            try:
                line = ser.readline()
            except Exception:
                continue
            if not line:
                continue
            text = line.decode("utf-8", "replace").rstrip("\r\n")
            out.write(text + "\n")
            out.flush()
            print(text)

    ser.close()
    print("EXIT=0")


if __name__ == "__main__":
    main()
