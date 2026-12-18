#!/usr/bin/env python3
"""Ask the broker of the printer what it does with a report of nine kilobytes.

The device reads the report of the printer over TLS. The broker may send the
report in one piece or cut it into pieces, and the size of the pieces decides
how big the room of the connection of the chip has to be.

The bench speaks MQTT by hand and looks at the records of TLS as they come:
the head of a record says how long it is.

The code of the printer is a secret of the user and it is not in this file: it
comes from the environment.

    XTOUCH_PRINTER_CODE=... ./tools/host/broker_bench2.py
"""
import os
import socket
import ssl
import struct
import sys
import time

HOST = os.environ.get("XTOUCH_PRINTER_HOST", "192.168.0.205")
PORT = int(os.environ.get("XTOUCH_PRINTER_PORT", "8883"))
USER = os.environ.get("XTOUCH_PRINTER_USER", "bblp")
PASSWORD = os.environ.get("XTOUCH_PRINTER_CODE", "")
TOPIC = os.environ.get("XTOUCH_PRINTER_TOPIC", "device/01P00A391800001/report")


def mqtt_connect(user, password):
    body = bytearray()
    body += bytes([0x00, 0x04]) + user.encode()
    body += bytes([0x00, 0x08]) + password.encode()
    body += bytes([0x00, 0x04]) + b"MQTT"
    body += bytes([0x04])  # the level of the protocol: 3.1.1
    body += bytes([0x02])  # the flags: clean
    body += struct.pack(">H", 10)  # the time to live
    variable = bytearray()
    variable += bytes([0x00, 0x04]) + b"MQTT"
    variable += bytes([0x04]) + bytes([0x02]) + struct.pack(">H", 60)
    payload = bytearray()
    payload += bytes([0x00]) + struct.pack(">H", len(user)) + user.encode()
    payload += bytes([0x01]) + struct.pack(">H", len(password)) + password.encode()
    remaining = len(variable) + len(payload)
    header = bytearray([0x10])
    while True:
        digit = remaining % 128
        remaining //= 128
        if remaining > 0:
            digit |= 0x80
        header.append(digit)
        if remaining == 0:
            break
    return bytes(header + variable + payload)


def mqtt_connect_with_id(client_id, user, password):
    """The CONNECT of the device: the name of the client is asked for first."""
    variable = bytearray()
    variable += bytes([0x00, 0x04]) + b"MQTT"
    variable += bytes([0x04]) + bytes([0x02]) + struct.pack(">H", 60)
    payload = bytearray()
    payload += struct.pack(">H", len(client_id)) + client_id.encode()
    payload += bytes([0x00]) + struct.pack(">H", len(user)) + user.encode()
    payload += bytes([0x01]) + struct.pack(">H", len(password)) + password.encode()
    remaining = len(variable) + len(payload)
    header = bytearray([0x10])
    while True:
        digit = remaining % 128
        remaining //= 128
        if remaining > 0:
            digit |= 0x80
        header.append(digit)
        if remaining == 0:
            break
    return bytes(header + variable + payload)


def mqtt_subscribe(topic):
    body = struct.pack(">H", 1) + struct.pack(">H", 1) + struct.pack(">H", len(topic)) + topic.encode()
    return bytes([0x82, len(body)]) + body


def records(data):
    """The records of TLS in the bytes, the head of each one."""
    found = []
    at = 0
    while at + 5 <= len(data):
        kind = data[at]
        length = struct.unpack(">H", data[at + 3:at + 5])[0]
        found.append((kind, length))
        at += 5 + length
    return found, at


def main():
    seconds = int(sys.argv[1]) if len(sys.argv) > 1 else 20

    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname = False
    context.verify_mode = ssl.CERT_NONE
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.maximum_version = ssl.TLSVersion.TLSv1_2

    incoming = ssl.MemoryBIO()
    outgoing = ssl.MemoryBIO()
    sock = socket.create_connection((HOST, PORT), timeout=20)
    secure = context.wrap_bio(incoming, outgoing)

    raw = b""

    def pump():
        nonlocal raw
        data = outgoing.read()
        if data:
            sock.sendall(data)
        try:
            piece = sock.recv(65536)
        except socket.timeout:
            return False
        if not piece:
            return False
        raw += piece
        incoming.write(piece)
        return True

    while True:
        try:
            secure.do_handshake()
            break
        except ssl.SSLWantReadError:
            if not pump():
                print("the broker closed the connection in the handshake")
                return 1

    print("the handshake is done")
    found, used = records(raw)
    print("the records of the handshake: %s" % [(kind, length) for kind, length in found])

    sock.sendall(mqtt_connect_with_id("XTOUCH-CLIENT-0123456789ABCDEF", USER, PASSWORD))
    raw = b""
    time.sleep(1.0)
    try:
        pump()
        if secure.pending():
            print("the answer of the broker: %r" % secure.read(4096))
    except (ssl.SSLError, OSError) as error:
        print("the broker refused the CONNECT: %s" % error)
        print("the bytes that came: %r" % raw)
        found, used = records(raw)
        print("the records of them: %s" % [(kind, length) for kind, length in found])
        return 1

    sock.sendall(mqtt_subscribe(TOPIC))
    time.sleep(1.0)
    if outgoing.pending:
        sock.sendall(outgoing.read())

    raw = b""
    end = time.time() + seconds
    try:
        while time.time() < end:
            if not pump():
                break
            if secure.pending():
                plain = secure.read(65536)
                if plain:
                    print("the broker sent %d bytes of plain text" % len(plain))
    except (ssl.SSLError, OSError) as error:
        print("the connection ended: %s" % error)

    found, used = records(raw)
    print("the records of the traffic: %d records, %d bytes" % (len(found), used))
    for kind, length in found:
        print("  a record of type %d and %d bytes" % (kind, length))

    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
