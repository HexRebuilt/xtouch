#!/usr/bin/env python3
"""Poll the portal of the device and say when it answers."""
import socket
import sys
import time

HOST = "192.168.0.83"
PORT = 443
SECONDS = int(sys.argv[1]) if len(sys.argv) > 1 else 120
GAP = float(sys.argv[2]) if len(sys.argv) > 2 else 2.0

start = time.time()
last = None
while time.time() - start < SECONDS:
    now = time.time() - start
    s = socket.socket()
    s.settimeout(1.0)
    try:
        s.connect((HOST, PORT))
        state = "OPEN"
    except Exception as e:
        state = type(e).__name__
    finally:
        s.close()
    if state != last:
        print("%7.1f s  %s" % (now, state), flush=True)
        last = state
    time.sleep(GAP)

print("%7.1f s  (the end)" % (time.time() - start))
