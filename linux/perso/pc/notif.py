#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Sends a notification to the iPod over Bluetooth, as the Android app of
android/ does: a test of the iPod's side (btnotif, the banner, the Notifs
app) from a Linux computer, without the phone. Python 3, nothing to install,
no root.

  python3 perso/pc/notif.py ADDRESS "Title" ["Text"] [--app NAME]

ADDRESS is the iPod's Bluetooth address (the Télécom. tile shows it). The
iPod has Bluetooth on (btnotif then waits on RFCOMM channel 3). The first
time, the link pairs the computer with the iPod on its own ("Just Works").
Prints what the iPod answers: "ok" (kept and shown) or "err".
"""
import argparse
import json
import socket
import sys
import time

CHANNEL = 3  # NOTIF_CHANNEL of bt/btnotif.c


def main():
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("address")
    a.add_argument("title")
    a.add_argument("text", nargs="?", default="")
    a.add_argument("--app", default="PC")
    a.add_argument("--channel", type=int, default=CHANNEL)
    o = a.parse_args()

    line = json.dumps({"app": o.app, "title": o.title, "text": o.text,
                       "time": time.strftime("%H:%M")}, ensure_ascii=False) + "\n"
    s = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_STREAM, socket.BTPROTO_RFCOMM)
    s.settimeout(20)
    try:
        s.connect((o.address, o.channel))
        f = s.makefile("rwb", buffering=0)
        hello = f.readline().decode(errors="replace").strip()
        print("iPod: " + hello)
        f.write(line.encode())
        print("iPod: " + f.readline().decode(errors="replace").strip())
    except OSError as e:
        sys.exit("notif: %s: %s (Bluetooth on, on both sides? btnotif running: "
                 "cat /tmp/btnotif.log on the iPod)" % (o.address, e))
    finally:
        s.close()


if __name__ == "__main__":
    main()
