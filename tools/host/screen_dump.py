#!/usr/bin/env python3
"""Put the pieces of the screen of the device together into a picture.

The device writes the pieces of its screen to the serial port when the build
of the test says so (the flag XTOUCH_DEBUG_SCREEN_DUMP). The pieces come as
runs: the length of the run and its colour. The script reads the log of the
serial port and writes a picture of the screen, so that the screen of the
chip can be looked at without the network of the user.

Usage:
  ./tools/host/screen_dump.py .out/device/serial-dump.log .out/host/device.ppm
"""
import sys

WIDTH = 320
HEIGHT = 240

MARK = "[SCREEN]"


def read_the_log(path):
    """The pieces of the screen that the device wrote."""
    pieces = []
    current = None

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            if MARK not in line:
                continue

            # The device says some things of its own with the same mark in
            # them ("[XTouch][SCREEN] Setup"), so the last mark of the line is
            # the one that counts.
            what = line.rsplit(MARK, 1)[1].strip()

            if what == "end":
                if current is not None:
                    pieces.append(current)
                    current = None
                continue

            parts = what.split()

            if len(parts) == 4 and all(part.isdigit() for part in parts):
                if current is not None:
                    pieces.append(current)

                current = (int(parts[0]), int(parts[1]), int(parts[2]),
                           int(parts[3]), "")
                continue

            if current is not None and what and all(c in "0123456789abcdef" for c in what):
                current = (current[0], current[1], current[2], current[3],
                           current[4] + what)

    if current is not None:
        pieces.append(current)

    return pieces


def spread(value, bits):
    """The colour of the device, in the eight bits of a picture."""
    top = 8 - bits
    return (value << top) | (value >> bits)


def build(pieces):
    """The screen of the device, as it was drawn."""
    screen = [None] * (WIDTH * HEIGHT)

    for x, y, width, height, runs in pieces:
        colours = []

        for at in range(0, len(runs), 6):
            count = int(runs[at:at + 2], 16)
            colour = int(runs[at + 2:at + 6], 16)
            colours.extend([colour] * count)

        for row in range(height):
            for column in range(width):
                index = row * width + column

                if index >= len(colours):
                    break

                px = x + column
                py = y + row

                if 0 <= px < WIDTH and 0 <= py < HEIGHT:
                    screen[py * WIDTH + px] = colours[index]

    return screen


def save(path, screen):
    with open(path, "wb") as handle:
        handle.write(b"P6\n%d %d\n255\n" % (WIDTH, HEIGHT))

        for colour in screen:
            if colour is None:
                handle.write(b"\x00\x00\x00")
                continue

            red = (colour >> 11) & 0x1f
            green = (colour >> 5) & 0x3f
            blue = colour & 0x1f

            handle.write(bytes((spread(red, 5), spread(green, 6),
                                spread(blue, 5))))


def main():
    if len(sys.argv) < 3:
        print(__doc__)

        return 1

    pieces = read_the_log(sys.argv[1])

    print("the device wrote %d pieces of the screen" % len(pieces))

    screen = build(pieces)

    drawn = sum(1 for colour in screen if colour is not None)

    print("%d of the %d pixels of the screen are in the pieces" % (drawn, WIDTH * HEIGHT))

    save(sys.argv[2], screen)

    print("the picture is %s" % sys.argv[2])

    return 0


if __name__ == "__main__":
    sys.exit(main())
