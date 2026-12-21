#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Keeps the iPod's Bluetooth pairings for its next starts.

Linux on the iPod keeps its pairings in RAM (/var/lib/bluetooth), and it
cannot write the iPod's disk: at each start they are gone, and the phone
has to be paired again. This reads them over the USB serial console (as
ipod.py does), Linux running and the phone paired, and writes
build/nanopen-bt-keys.tar, beside linux.bin. "make copy" then puts it on
the iPod (iOS/nanopen-bt-keys.tar), and "bt on" brings the pairings back
from there at each start: the phone's app connects again by itself.

  python3 perso/pc/bt-keys.py          saves them; then on the iPod Power
                                       2 s (Volume + held), ./start remount,
                                       make copy, ./start eject
  python3 perso/pc/bt-keys.py --show   only lists the iPod's pairings

Only devices with a link key are kept (the phone, a PC paired for
notif.py...), not bluetoothd's cache. The file holds the link keys:
whoever has it can pass for the iPod to the phone. It stays in build/ (not
in git, readable by you only) and on the iPod. To forget them: delete
iOS/nanopen-bt-keys.tar from the iPod, and build/nanopen-bt-keys.tar. A
phone paired again later has a new key: run this again.
"""
import base64
import configparser
import io
import os
import sys
import tarfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ipod import Ipod  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "build", "nanopen-bt-keys.tar")
# the iPod's pairings, as a tar in base64 between two marks (written split
# in the command, so that its echo does not look like them)
CMD = ("cd /var/lib/bluetooth 2>/dev/null && f=$(grep -l '^\\[LinkKey\\]' */*/info 2>/dev/null); "
       "echo KEYS''BEGIN; [ -n \"$f\" ] && tar -cf - $f | base64; echo KEYS''END")
KINDS = {1: "computer", 2: "phone", 4: "audio", 5: "keyboard/mouse"}


def is_addr(s):
    p = s.split(":")
    return len(p) == 6 and all(len(x) == 2 and all(c in "0123456789ABCDEF" for c in x) for x in p)


def fetch():
    ipod = Ipod()
    ipod.shell()
    try:
        out, status = ipod.run(CMD, 30)
    finally:
        ipod.leave()
    if status is None or "KEYSBEGIN" not in out or "KEYSEND" not in out:
        sys.exit("bt-keys: no answer from the iPod's shell (Linux running? USB console On?)")
    b64 = out.split("KEYSBEGIN", 1)[1].split("KEYSEND", 1)[0]
    data = base64.b64decode("".join(b64.split())) if b64.strip() else b""
    found = []
    if data:
        with tarfile.open(fileobj=io.BytesIO(data)) as t:
            for m in t.getmembers():
                parts = m.name.split("/")
                if (m.isfile() and len(parts) == 3 and parts[2] == "info"
                        and is_addr(parts[0]) and is_addr(parts[1]) and m.size < 16384):
                    found.append((parts[0], parts[1], t.extractfile(m).read()))
    return found


def describe(info):
    c = configparser.ConfigParser(interpolation=None, strict=False)
    c.optionxform = str
    try:
        c.read_string(info.decode(errors="replace"))
    except configparser.Error:
        return "?", "?"
    name = c.get("General", "Name", fallback="?")
    try:
        major = (int(c.get("General", "Class", fallback="0"), 0) >> 8) & 0x1f
    except ValueError:
        major = 0
    return name, KINDS.get(major, "other")


def write(found):
    buf = io.BytesIO()
    now = int(time.time())
    with tarfile.open(fileobj=buf, mode="w", format=tarfile.USTAR_FORMAT) as t:
        dirs = set()
        for adapter, dev, info in found:
            for d in (adapter, adapter + "/" + dev):
                if d not in dirs:
                    dirs.add(d)
                    ti = tarfile.TarInfo(d)
                    ti.type, ti.mode, ti.mtime = tarfile.DIRTYPE, 0o700, now
                    t.addfile(ti)
            ti = tarfile.TarInfo(adapter + "/" + dev + "/info")
            ti.size, ti.mode, ti.mtime = len(info), 0o600, now
            t.addfile(ti, io.BytesIO(info))
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    tmp = OUT + ".part"
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "wb") as f:
        f.write(buf.getvalue())
    os.chmod(tmp, 0o600)
    os.replace(tmp, OUT)


def main():
    a = sys.argv[1:]
    if a not in ([], ["--show"]):
        sys.exit(__doc__)
    found = fetch()
    if not found:
        sys.exit("bt-keys: the iPod has no pairing. Pair the phone first (Music tile), "
                 "then run this again, before the iPod restarts.")
    for adapter, dev, info in found:
        name, kind = describe(info)
        print("  %s  %-14s %s" % (dev, kind, name))
    if a:
        return 0
    write(found)
    print("Saved: %s (%d pairing%s)." % (os.path.normpath(OUT), len(found), "s" if len(found) > 1 else ""))
    print("Next: on the iPod Power 2 s, Volume + held, then ./start remount, make copy, ./start eject.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
