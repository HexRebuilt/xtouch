#!/usr/bin/env python3
"""Look at the colours of a picture of a screen of the device.

The pictures of the screens are written by the harness of the user interface
(the test/host/ui). The harness writes them in the format of the device: five
bits of red, six of green and five of blue, spread out to eight bits of each.

The script says where the colours of the plate of the objects are, so that the
red of the objects that are going to be skipped and the red of the objects that
are skipped already can be seen without opening the picture by eye.

Usage:
  ./tools/host/picture_colours.py .out/host/xtouch-objects-skipping.ppm
"""
import sys

WIDTH = 320
HEIGHT = 240

COLOURS = {
    "the red of the skip": (0xD3, 0x2F, 0x2F),
    "the dark red of the skip": (0x7A, 0x1A, 0x1A),
    "the grey of an object": (0x3A, 0x3A, 0x3C),
    "the white of the edge of an object": (0xFF, 0xFF, 0xFF),
}


def read(path):
    with open(path, "rb") as handle:
        data = handle.read()

    parts = data.split(b"\n", 3)

    if parts[0] != b"P6":
        raise SystemExit("the file is not a picture of the harness")

    width, height = map(int, parts[1].split())

    return width, height, parts[3]


def near(colour, target, tolerance=12):
    return all(abs(colour[i] - target[i]) <= tolerance for i in range(3))


def places(pixels, width, height, target):
    """The places of the colour, with the box that holds them."""
    boxes = []
    seen = set()

    for y in range(height):
        for x in range(width):
            if (x, y) in seen or not near(at(pixels, width, x, y), target):
                continue

            stack = [(x, y)]
            seen.add((x, y))
            x0 = x1 = x
            y0 = y1 = y
            count = 0

            while stack:
                cx, cy = stack.pop()
                count += 1
                x0 = min(x0, cx)
                x1 = max(x1, cx)
                y0 = min(y0, cy)
                y1 = max(y1, cy)

                for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1)):
                    if 0 <= nx < width and 0 <= ny < height:
                        if (nx, ny) not in seen and near(at(pixels, width, nx, ny), target):
                            seen.add((nx, ny))
                            stack.append((nx, ny))

            if count >= 8:
                boxes.append((x0, y0, x1, y1, count))

    return boxes


def at(pixels, width, x, y):
    i = (y * width + x) * 3

    return (pixels[i], pixels[i + 1], pixels[i + 2])


def spread(colour):
    """The colour of the device, in the eight bits of a picture."""
    red = colour[0] >> 3
    green = colour[1] >> 2
    blue = colour[2] >> 3

    return ((red << 3) | (red >> 2), (green << 2) | (green >> 4), (blue << 3) | (blue >> 2))


def exact_places(pixels, width, height, target):
    """The box of the pixels that are exactly of the colour."""
    x0 = y0 = 1 << 30
    x1 = y1 = -1
    count = 0

    for y in range(height):
        for x in range(width):
            if at(pixels, width, x, y) != target:
                continue

            count += 1
            x0 = min(x0, x)
            x1 = max(x1, x)
            y0 = min(y0, y)
            y1 = max(y1, y)

    if count == 0:
        return None

    return (x0, y0, x1, y1, count)


def main():
    if len(sys.argv) < 2:
        print(__doc__)

        return 1

    for path in sys.argv[1:]:
        width, height, pixels = read(path)

        print("the picture %s is %d by %d" % (path, width, height))

        for name, target in COLOURS.items():
            exact = exact_places(pixels, width, height, spread(target))
            boxes = places(pixels, width, height, target)

            print("  %s: %d places" % (name, len(boxes)))

            if exact is not None:
                x0, y0, x1, y1, count = exact

                print("    the colour itself is in x %d..%d, y %d..%d, %d pixels"
                      % (x0, x1, y0, y1, count))

            for box in boxes[:8]:
                x0, y0, x1, y1, count = box
                middle = at(pixels, width, (x0 + x1) // 2, (y0 + y1) // 2)

                print("    x %d..%d, y %d..%d, %d pixels, the colour is %s"
                      % (x0, x1, y0, y1, count, middle))

    return 0


if __name__ == "__main__":
    sys.exit(main())
