#!/usr/bin/env python3
"""Watches the printer's bridge from the computer: what it pushes, when, and
when it closes.

The device of the bench talks to the bridge of BambuBuddy over MQTT on port
8883. The device says the bridge sends the head of a record and never the
body, and that the bridge never answers the ping. This program is the other
side of the same conversation: it connects, it subscribes to the report of
the printer, it sends a ping of its own at the tenth and the sixtieth
second, and it says every byte that comes, with the time of it.

Usage: bridge_observe.py <seconds> [--host IP] [--ca PATH] [--user bblp] [--pass CODE]
"""

import argparse
import os
import random
import select
import socket
import ssl
import string
import sys
import time

MQTT_CONNECT = 0x10
MQTT_CONNACK = 0x20
MQTT_PUBLISH = 0x30
MQTT_PUBACK = 0x40
MQTT_SUBSCRIBE = 0x82
MQTT_SUBACK = 0x90
MQTT_PINGREQ = 0xC0
MQTT_PINGRESP = 0xD0
MQTT_DISCONNECT = 0xE0


def enc_remaining_length(n):
    out = bytearray()
    while True:
        b = n % 128
        n //= 128
        if n > 0:
            b |= 0x80
        out.append(b)
        if n == 0:
            return bytes(out)


def enc_string(s):
    b = s.encode("utf-8")
    return len(b).to_bytes(2, "big") + b


def build_connect(client_id, user, password, keepalive):
    vh = enc_string("MQTT") + bytes([4, 0xC2]) + keepalive.to_bytes(2, "big")
    payload = enc_string(client_id) + enc_string(user) + enc_string(password)
    body = vh + payload
    return bytes([MQTT_CONNECT]) + enc_remaining_length(len(body)) + body


def build_subscribe(packet_id, topic):
    body = packet_id.to_bytes(2, "big") + enc_string(topic) + bytes([0])
    return bytes([MQTT_SUBSCRIBE]) + enc_remaining_length(len(body)) + body


def build_pingreq():
    return bytes([MQTT_PINGREQ, 0])


def build_publish(topic, payload, packet_id=0):
    body = enc_string(topic) + payload
    return bytes([MQTT_PUBLISH]) + enc_remaining_length(len(body)) + body


def recv_exact(sock, n):
    buf = b""
    while len(buf) < n:
        try:
            chunk = sock.recv(n - len(buf))
        except (ssl.SSLWantReadError, socket.timeout):
            time.sleep(0.01)
            continue
        if not chunk:
            return None
        buf += chunk
    return buf


def read_packet(sock, buf):
    """Returns (pkt_type, buf_rest) or (None, buf) when incomplete or closed."""
    if len(buf) < 2:
        return None, buf
    hdr = buf[0]
    mult = 1
    length = 0
    i = 1
    while True:
        if len(buf) <= i:
            return None, buf
        b = buf[i]
        length += (b & 127) * mult
        mult *= 128
        i += 1
        if not (b & 0x80):
            break
        if i > 4:
            raise ValueError("bad remaining length")
    if len(buf) < i + length:
        return None, buf
    body = buf[i:i + length]
    return (hdr, body), buf[i + length:]


DUMP_PATH = None
LED_STATE = {"want": None, "sent": False, "last": None}


def describe(hdr, body, t0):
    global DUMP_PATH
    typ = hdr & 0xF0
    when = time.time() - t0
    if hdr == MQTT_CONNACK:
        rc = body[1] if len(body) > 1 else -1
        print(f"[{when:7.2f}] CONNACK rc={rc}", flush=True)
        return rc
    if hdr == MQTT_SUBACK:
        print(f"[{when:7.2f}] SUBACK granted={list(body[2:])}", flush=True)
        return None
    if typ == MQTT_PUBLISH:
        qos = (hdr >> 3) & 3
        tl = (body[0] << 8) + body[1]
        topic = body[2:2 + tl].decode("utf-8", "replace")
        rest = body[2 + tl:]
        pid = None
        if qos > 0:
            pid = (rest[0] << 8) + rest[1]
            rest = rest[2:]
        print(f"[{when:7.2f}] PUBLISH topic={topic} qos={qos} pid={pid} payload={len(rest)} bytes "
              f"head={rest[:60]!r}", flush=True)
        if DUMP_PATH is not None and not os.path.exists(DUMP_PATH):
            with open(DUMP_PATH, "wb") as f:
                f.write(rest)
            print(f"the whole of the first report is in {DUMP_PATH}", flush=True)
        if LED_STATE["want"] is not None and topic.endswith("/report"):
            import json as _json
            try:
                doc = _json.loads("{" + rest.decode("utf-8", "replace"))
                lr = doc.get("print", {}).get("lights_report")
                mode = lr[0].get("mode") if lr else None
                if mode != LED_STATE["last"]:
                    LED_STATE["last"] = mode
                    print(f"[{when:7.2f}] lights_report is now: {mode}", flush=True)
            except Exception:
                pass
        return None
    if hdr == MQTT_PINGRESP:
        print(f"[{when:7.2f}] PINGRESP  <-- the bridge answers the ping", flush=True)
        return None
    print(f"[{when:7.2f}] other packet type={hdr:#x} len={len(body)}", flush=True)
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("seconds", type=int)
    ap.add_argument("--host", default="192.168.0.205")
    ap.add_argument("--port", type=int, default=8883)
    ap.add_argument("--ca", default=os.path.expanduser("~/Downloads/bambuddy-virtual-printer-ca.crt"))
    ap.add_argument("--user", default="bblp")
    ap.add_argument("--pass", dest="password", default="")
    ap.add_argument("--topic", default="device/01P00A380200138/report")
    ap.add_argument("--poke", action="store_true",
                    help="sends the commands the device sends when it connects (pushall and "
                         "get_version) after the baseline, and watches whether the pushes go on")
    ap.add_argument("--poke-at", type=float, default=8.0)
    ap.add_argument("--keepalive", type=int, default=60)
    ap.add_argument("--id-prefix", default="XTOUCH-OBSERVE",
                    help="the prefix of the client id, so the program can wear the name of the device")
    ap.add_argument("--rcvbuf", type=int, default=0,
                    help="the size of the room of the socket (SO_RCVBUF), so the program can wear "
                         "the small window of the device; 0 leaves the room as it is")
    ap.add_argument("--tls12", action="store_true",
                    help="speaks TLS 1.2 only, the way the library of the chip does (mbedTLS 2.28 "
                         "does not know TLS 1.3)")
    ap.add_argument("--dump", default=None,
                    help="writes the whole of the first report to this file, so the keys of it "
                         "can be looked for")
    ap.add_argument("--led", default=None, choices=["on", "off"],
                    help="sends the command of the chamber light (ledctrl) three seconds after "
                         "the subscription, and watches whether lights_report changes")
    args = ap.parse_args()

    # The chain of the bridge was checked against this very CA from the
    # computer already (the handshake of the device and the test of openssl
    # s_client both take it). OpenSSL 3.x of the computer asks for an
    # Authority Key Identifier that the CA of the bridge does not carry, and
    # the library of the chip does not ask for it. This program is a tool of
    # the bench, so the check is left to the test that was already made.
    ctx = ssl._create_unverified_context()
    if args.tls12:
        ctx.minimum_version = ssl.TLSVersion.TLSv1_2
        ctx.maximum_version = ssl.TLSVersion.TLSv1_2

    global DUMP_PATH
    DUMP_PATH = args.dump

    client_id = args.id_prefix + "-" + "".join(random.choices(string.ascii_uppercase + string.digits, k=10))
    print(f"connecting to {args.host}:{args.port} as {client_id} user={args.user!r} pass={args.password!r}", flush=True)

    raw = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    raw.settimeout(10)
    if args.rcvbuf > 0:
        raw.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, args.rcvbuf)
        actual = raw.getsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF)
        print(f"the room of the socket was asked for {args.rcvbuf} and the kernel gives {actual}", flush=True)
    raw.connect((args.host, args.port))
    raw.settimeout(None)
    sock = ctx.wrap_socket(raw, server_hostname=args.host)
    print(f"TLS up: {sock.version()} cipher={sock.cipher()[0]}", flush=True)

    t0 = time.time()
    sock.sendall(build_connect(client_id, args.user, args.password, args.keepalive))
    print(f"[{0.0:7.2f}] CONNECT sent (keepalive {args.keepalive}, id {client_id})", flush=True)

    buf = b""
    rc = None
    deadline = t0 + args.seconds
    ping_at = [t0 + 10, t0 + 60, t0 + 90]
    sock.setblocking(False)
    poked = False

    while time.time() < deadline:
        try:
            ready, _, _ = select.select([sock], [], [], 0.2)
        except (OSError, ValueError):
            break
        if ready:
            try:
                chunk = sock.recv(65536)
            except (ssl.SSLWantReadError, socket.timeout):
                chunk = None
            except ssl.SSLError as e:
                print(f"[{time.time() - t0:7.2f}] TLS error: {e}", flush=True)
                break
            except OSError as e:
                print(f"[{time.time() - t0:7.2f}] socket error: {e}", flush=True)
                break
            if chunk is None:
                continue
            if not chunk:
                print(f"[{time.time() - t0:7.2f}] the bridge closed the connection (EOF)", flush=True)
                break
            buf += chunk
            while True:
                try:
                    pkt, buf = read_packet(sock, buf)
                except ValueError as e:
                    print(f"[{time.time() - t0:7.2f}] {e}", flush=True)
                    pkt = None
                    break
                if pkt is None:
                    break
                hdr, body = pkt
                if hdr == MQTT_CONNACK and rc is None:
                    rc = describe(hdr, body, t0)
                    if rc != 0:
                        print("the bridge refused the connection; stopping", flush=True)
                        return 1
                    sock.sendall(build_subscribe(1, args.topic))
                    print(f"[{time.time() - t0:7.2f}] SUBSCRIBE {args.topic}", flush=True)
                else:
                    describe(hdr, body, t0)
        now = time.time()
        if args.led and not LED_STATE["sent"] and rc == 0 and (now - t0) >= 3.0:
            LED_STATE["sent"] = True
            LED_STATE["want"] = args.led
            request_topic = args.topic.replace("/report", "/request")
            led = ('{"system":{"command":"ledctrl","led_node":"chamber_light",'
                   '"sequence_id":"900003","led_mode":"%s","led_on_time":500,'
                   '"led_off_time":500,"loop_times":0,"interval_time":0},'
                   '"user_id":"123456789"}' % args.led).encode()
            sock.sendall(build_publish(request_topic, led))
            print(f"[{now - t0:7.2f}] PUBLISH ledctrl {args.led} -> {request_topic}", flush=True)
        if args.poke and not poked and rc == 0 and (now - t0) >= args.poke_at:
            poked = True
            request_topic = args.topic.replace("/report", "/request")
            pushall = (b'{"pushing":{"command":"pushall","version":1,"push_target":1,'
                       b'"sequence_id":"900001"},"user_id":"123456789"}')
            sock.sendall(build_publish(request_topic, pushall))
            print(f"[{now - t0:7.2f}] PUBLISH pushall -> {request_topic} (the command of the device)", flush=True)
            getver = b'{"info":{"command":"get_version","sequence_id":"900002"}}'
            sock.sendall(build_publish(request_topic, getver))
            print(f"[{now - t0:7.2f}] PUBLISH get_version -> {request_topic} (the command of the device)", flush=True)
        if ping_at and now >= ping_at[0]:
            ping_at.pop(0)
            sock.sendall(build_pingreq())
            print(f"[{now - t0:7.2f}] PINGREQ sent (the test of the answer)", flush=True)

    try:
        sock.sendall(build_disconnect())
    except OSError:
        pass
    sock.close()
    return 0


def build_disconnect():
    return bytes([MQTT_DISCONNECT, 0])


if __name__ == "__main__":
    sys.exit(main())