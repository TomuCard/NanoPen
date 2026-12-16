#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The computer's side of the iPod's btlink (perso/tools/btlink.c): lines of
text each way over one Bluetooth L2CAP channel. Linux, Python 3, nothing to
install, no root.

  python3 perso/pc/btlink.py ADDRESS [--psm N]   opens the channel to the iPod
                                                 (the iPod runs "btlink -l")
  python3 perso/pc/btlink.py -l [--psm N]        waits for the iPod to open it
                                                 (the iPod runs "btlink ADDRESS")

Each line typed (or piped in) goes out as one message; each message that
comes in is printed as one line. One message is one L2CAP packet, 1 to 672
bytes, on PSM 0x1001 unless another is given. With ADDRESS it ends when the
input ends or the iPod closes. --count prints, when a channel closes, how
many messages and bytes came in and how fast.

To wait for the iPod (-l), the computer has to accept a link from it:
either it is visible at that moment (its Bluetooth settings are open), or
the iPod is one of its trusted devices ("bluetoothctl trust ADDRESS").
"""
import argparse
import os
import select
import socket
import sys
import time

MAX_MSG = 672


def note(text):
    print("btlink: " + text, file=sys.stderr, flush=True)


class Input:
    """Lines from the standard input, read without Python's own buffer, so
    that select() never sleeps on a line that was already read."""

    def __init__(self):
        self.fd = sys.stdin.fileno()
        self.buf = b""
        self.open = True

    def lines(self):
        data = os.read(self.fd, 65536)
        if not data:
            self.open = False
            data, self.buf = self.buf, b""
            return [data] if data else []
        *whole, self.buf = (self.buf + data).split(b"\n")
        return whole


def relay(c, peer, inp, count):
    """Until the other side closes, or until the input ends (and returns
    True then)."""
    n = size = 0
    first = last = None
    try:
        while True:
            ready, _, _ = select.select([c, inp.fd] if inp.open else [c], [], [])
            if c in ready:
                msg = c.recv(4096)
                if not msg:
                    note("%s closed the channel" % peer)
                    return False
                last = time.monotonic()
                first = first or last
                n, size = n + 1, size + len(msg)
                if not count:
                    sys.stdout.write(msg.decode("utf-8", "replace") + "\n")
                    sys.stdout.flush()
            if inp.fd in ready:
                for line in inp.lines():
                    line = line.rstrip(b"\r")[:MAX_MSG]
                    if line:
                        c.send(line)
                if not inp.open:
                    return True
    except OSError as e:
        note("%s: %s" % (peer, e.strerror or e))
        return False
    finally:
        if count and n > 1:
            t = (last - first) or 1e-9
            note("%d messages, %d bytes; %.1f KB/s over the %.2f s after the first" %
                 (n, size, (size - size / n) / t / 1024, t))
        elif count:
            note("%d messages, %d bytes" % (n, size))


def main():
    ap = argparse.ArgumentParser(description="lines of text each way with the iPod's btlink")
    ap.add_argument("address", nargs="?", help="the iPod's Bluetooth address")
    ap.add_argument("-l", "--listen", action="store_true", help="wait for the iPod")
    ap.add_argument("--psm", type=lambda v: int(v, 0), default=0x1001)
    ap.add_argument("--count", action="store_true", help="count what comes in, do not print it")
    a = ap.parse_args()
    if a.listen == bool(a.address):
        ap.error("give the iPod's ADDRESS, or -l")
    inp = Input()
    s = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_L2CAP)
    if not a.listen:
        try:
            s.connect((a.address, a.psm))
        except OSError as e:
            note("no channel to %s, PSM 0x%04x: %s" % (a.address, a.psm, e.strerror or e))
            return 1
        note("channel open to %s" % a.address)
        relay(s, a.address, inp, a.count)
        s.close()
        return 0
    s.bind((socket.BDADDR_ANY, a.psm))
    s.listen(1)
    note("waiting on PSM 0x%04x" % a.psm)
    while True:
        c, (peer, _) = s.accept()
        note("channel open from %s" % peer)
        while relay(c, peer, inp, a.count):
            pass        # the input ended: go on receiving
        c.close()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
