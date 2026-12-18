#!/usr/bin/env python3
"""Take the screen of the device and write it as a PPM picture.

The device streams its screen in pieces: a head of twelve bytes and the
colours of the pixels. The colours are either raw (two bytes per pixel) or in
runs (a length and a colour).
"""
import socket
import ssl
import struct
import sys
import time

WIDTH = 320
HEIGHT = 240
HEAD = 12

CLEAR = 1
PIECE = 2
PING = 3
RUNS = 1


def main():
    host = sys.argv[1] if len(sys.argv) > 1 else "192.168.0.83"
    out = sys.argv[2] if len(sys.argv) > 2 else "screen.ppm"
    seconds = int(sys.argv[3]) if len(sys.argv) > 3 else 120

    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname = False
    context.verify_mode = ssl.CERT_NONE

    raw = socket.create_connection((host, 443), timeout=20)
    sock = context.wrap_socket(raw, server_hostname=host)

    sock.sendall(b"GET /screen HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n" % host.encode())

    # The head of the answer ends with an empty line.
    buffer = b""
    while b"\r\n\r\n" not in buffer:
        piece = sock.recv(1)
        if not piece:
            print("the answer of the device ended before the head")
            return 1
        buffer += piece
    print("the head of the answer: %r" % buffer.split(b"\r\n")[0])

    picture = [[(0, 0, 0)] * WIDTH for _ in range(HEIGHT)]
    drawn = 0
    buffer = bytearray(buffer)

    def need(count):
        while len(buffer) < count:
            piece = sock.recv(65536)
            if not piece:
                raise EOFError("the stream ended")
            buffer.extend(piece)

    end = time.time() + seconds
    try:
        while time.time() < end:
            need(HEAD)
            head = bytes(buffer[:HEAD])
            del buffer[:HEAD]
            kind = head[0]
            flags = head[1]
            x, y, w, h, colours = struct.unpack("<HHHHH", head[2:12])
            need(colours)
            body = bytes(buffer[:colours])
            del buffer[:colours]

            if kind == CLEAR:
                print("the browser is told to clear its canvas")
                continue
            if kind == PING:
                continue
            if kind != PIECE:
                continue

            if flags & RUNS:
                offset = 0
                for row in range(y, min(y + h, HEIGHT)):
                    column = x
                    while column < x + w:
                        if offset + 3 > len(body):
                            break
                        length = body[offset]
                        colour = struct.unpack("<H", body[offset + 1:offset + 3])[0]
                        offset += 3
                        red = ((colour >> 11) & 0x1F) << 3
                        green = ((colour >> 5) & 0x3F) << 2
                        blue = (colour & 0x1F) << 3
                        for column in range(column, min(column + length, x + w)):
                            if 0 <= column < WIDTH and 0 <= row < HEIGHT:
                                picture[row][column] = (red, green, blue)
                        column += length
            else:
                offset = 0
                for row in range(y, min(y + h, HEIGHT)):
                    for column in range(x, min(x + w, WIDTH)):
                        if offset + 2 > len(body):
                            break
                        colour = struct.unpack("<H", body[offset:offset + 2])[0]
                        offset += 2
                        red = ((colour >> 11) & 0x1F) << 3
                        green = ((colour >> 5) & 0x3F) << 2
                        blue = (colour & 0x1F) << 3
                        picture[row][column] = (red, green, blue)

            drawn += 1
            if drawn % 5 == 0:
                print("pieces: %d" % drawn)
    except (EOFError, socket.timeout, ssl.SSLError, ConnectionResetError) as error:
        print("the stream ended: %s" % error)

    with open(out, "wb") as handle:
        handle.write(b"P6\n%d %d\n255\n" % (WIDTH, HEIGHT))
        for row in picture:
            for pixel in row:
                handle.write(bytes(pixel))

    print("the picture is in %s, %d pieces" % (out, drawn))
    return 0


if __name__ == "__main__":
    sys.exit(main())
