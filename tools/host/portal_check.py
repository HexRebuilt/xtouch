#!/usr/bin/env python3
"""Ask the portal of the device for its pages and say what came back.

The portal of the device is a real server on a real chip: the page is built
and written while the chip is doing other things, and the answer can take
seconds. A browser that gives up too early says "the device is not there",
when the truth is "the device was busy". This tool therefore asks more than
once and writes down every answer, with the time it took.

The certificate of the device is its own (the portal makes one for itself),
so the tool does not check it. This is a tool of the bench, not a part of
the firmware: the firmware never talks without checking the certificate.

    tools/host/portal_check.py [host] [rounds] [timeout]

The pages are written into .out/device/portal-<name>-<round>.html
"""
import os
import ssl
import sys
import time
import urllib.error
import urllib.request

HOST = sys.argv[1] if len(sys.argv) > 1 else "192.168.0.83"
ROUNDS = int(sys.argv[2]) if len(sys.argv) > 2 else 5
TIMEOUT = float(sys.argv[3]) if len(sys.argv) > 3 else 60.0

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(REPO, ".out", "device")

PATHS = [
    ("page", "/"),
    ("ams", "/ams/list"),
    ("mirror", "/mirror"),
]

# The words that must be in the page of the device. The page has to tell the
# user which software is on the device and what the device knows about the
# certificate of the printer.
WANTED = [
    "The software of the device is",
    "certificate",
]


def main():
    os.makedirs(OUT, exist_ok=True)

    # The certificate of the device is its own; the bench does not judge it.
    context = ssl._create_unverified_context()

    for round_no in range(1, ROUNDS + 1):
        for name, path in PATHS:
            url = "https://%s%s" % (HOST, path)
            target = os.path.join(OUT, "portal-%s-%d.html" % (name, round_no))
            began = time.time()
            code = None
            try:
                with urllib.request.urlopen(url, timeout=TIMEOUT, context=context) as answer:
                    body = answer.read()
                    code = answer.status
            except urllib.error.HTTPError as error:
                body = error.read()
                code = error.code
            except Exception as error:
                print("%2d %-7s %-10s no answer (%s) after %.1f s"
                      % (round_no, name, str(code or "---"), type(error).__name__,
                         time.time() - began), flush=True)
                continue

            took = time.time() - began
            with open(target, "wb") as handle:
                handle.write(body)

            text = body.decode("utf-8", "replace")
            found = [word for word in WANTED if word in text]

            print("%2d %-7s %-10s %6d bytes  %5.1f s  %s"
                  % (round_no, name, str(code), len(body), took,
                     ("has: " + ", ".join(found)) if found else "no wanted words"),
                  flush=True)

        if round_no < ROUNDS:
            time.sleep(2)

    print("the pages are in %s" % OUT)


if __name__ == "__main__":
    main()
