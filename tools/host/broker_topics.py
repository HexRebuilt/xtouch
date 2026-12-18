#!/usr/bin/env python3
"""Ask the broker of the printer which topic it publishes the report on.

The device subscribes to device/<serial>/report, where <serial> is the serial
of the device. The broker of the virtual printer may serve another printer.
The bench subscribes to both topics and says which one carries the report.

The code of the printer is a secret of the user and it is not in this file: it
comes from the environment.

    XTOUCH_PRINTER_CODE=... ./tools/host/broker_topics.py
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
TOPICS = [
    "device/01P00A380200138/report",
    "device/01P00A391800001/report",
]


def mqtt_connect_with_id(client_id, user, password):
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


def mqtt_subscribe(topics):
    body = struct.pack(">H", len(topics))
    for topic in topics:
        body += struct.pack(">H", len(topic)) + topic.encode()
    return bytes([0x82, len(body)]) + body


def mqtt_publish(topic, payload):
    body = struct.pack(">H", len(topic)) + topic.encode() + payload
    header = bytearray([0x30])
    remaining = len(body)
    while True:
        digit = remaining % 128
        remaining //= 128
        if remaining > 0:
            digit |= 0x80
        header.append(digit)
        if remaining == 0:
            break
    return bytes(header + body)


def mqtt_subscribe_all(topics):
    """The SUBSCRIBE of the device, one topic at a time."""
    out = b""
    for topic in topics:
        body = struct.pack(">H", 1) + struct.pack(">H", 1)
        body += struct.pack(">H", len(topic)) + topic.encode()
        out += bytes([0x82, len(body)]) + body
    return out


def main():
    seconds = int(sys.argv[1]) if len(sys.argv) > 1 else 30

    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname = False
    context.verify_mode = ssl.CERT_NONE
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.maximum_version = ssl.TLSVersion.TLSv1_2

    incoming = ssl.MemoryBIO()
    outgoing = ssl.MemoryBIO()
    sock = socket.create_connection((HOST, PORT), timeout=20)
    secure = context.wrap_bio(incoming, outgoing)

    def pump():
        data = outgoing.read()
        if data:
            sock.sendall(data)
        try:
            piece = sock.recv(65536)
        except socket.timeout:
            return False
        if not piece:
            return False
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

    sock.sendall(mqtt_connect_with_id("XTOUCH-CLIENT-0123456789ABCDEF", USER, PASSWORD))
    time.sleep(1.0)
    try:
        pump()
        if secure.pending():
            print("the answer of the broker: %r" % secure.read(4096))
    except (ssl.SSLError, OSError) as error:
        print("the broker refused the CONNECT: %s" % error)
        return 1

    sock.sendall(mqtt_subscribe_all(TOPICS))
    time.sleep(1.0)
    if outgoing.pending:
        sock.sendall(outgoing.read())

    print("the bench is subscribed to %s" % TOPICS)

    end = time.time() + seconds
    try:
        while time.time() < end:
            if not pump():
                print("the broker closed the connection")
                break
            if secure.pending():
                plain = secure.read(65536)
                if plain:
                    print("the broker sent %d bytes of plain text" % len(plain))
                    print("  the first bytes: %r" % plain[:80])
    except (ssl.SSLError, OSError) as error:
        print("the connection ended: %s" % error)

    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
