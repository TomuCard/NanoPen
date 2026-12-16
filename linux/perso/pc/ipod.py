#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A hand on Linux running on the iPod, from a computer, over the iPod's USB
serial console (initramfs/usbconsole): for work on an app on the real iPod
without a new linux.bin each time.

On the iPod: Linux tile, Réglages, "USB serial console" On, dock cable in
the computer. The computer then has one more serial port (/dev/ttyACM0 on
Linux; the user must be in the group "dialout"). Needs pyserial (the Ubuntu
package python3-serial).

  python3 perso/pc/ipod.py log [SECONDS]     the kernel's log from the start,
                                             then SECONDS (4) of what follows
  python3 perso/pc/ipod.py sh 'CMD' ...      each CMD in a shell on the iPod,
                                             with what it printed
  python3 perso/pc/ipod.py put FILE [DEST]   FILE into the iPod's memory, as
                                             /tmp/NAME unless DEST is given
  python3 perso/pc/ipod.py try FILE [ARG...] put, then run it on the iPod's
                                             screen until it ends (Home, in
                                             an app); the home screen waits
                                             meanwhile. Ctrl+C stops it.

PORT=/dev/ttyACM0 and T=60 (seconds to wait for a command) unless set in
the environment.

Everything lands in the iPod's RAM (/tmp): it is gone at the next start,
and nothing is written to the iPod's disk, which this Linux cannot write.
A file goes over as lines of base64, a few at a time (the iPod's serial
input holds little), and is checked there with SHA-256: about 2 KB a
second, so half a minute for an app.

"try" borrows the screen from the home screen, which stops drawing and
reading touches on SIGUSR1 and takes the screen back on SIGUSR2 (its number
is in /tmp/term.pid). Holding Power does
not close a program started this way: only the program itself, or Ctrl+C
here.
"""
import base64
import hashlib
import os
import re
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("ipod.py needs pyserial: sudo apt install python3-serial")

PORT = os.environ.get("PORT", "/dev/ttyACM0")
T = float(os.environ.get("T", "60"))
PAUSE_HOME = 'p=$(cat /tmp/term.pid 2>/dev/null); [ -n "$p" ] && kill -USR1 $p'
RESUME_HOME = 'p=$(cat /tmp/term.pid 2>/dev/null); [ -n "$p" ] && kill -USR2 $p'


class Ipod:
    def __init__(self):
        try:
            self.s = serial.Serial(PORT, 115200, timeout=0.2)
        except (serial.SerialException, OSError) as e:
            sys.exit("No iPod on %s (%s).\nOn the iPod: Linux tile, Réglages, USB serial console On, "
                     "cable in. PORT=... names another port." % (PORT, e))
        self.n = 0

    def rd(self):
        # another program on the port (ModemManager looks at every new
        # serial port for a few seconds) makes a read fail now and then
        try:
            return self.s.read(4096)
        except serial.SerialException:
            time.sleep(0.1)
            return b""

    def read_for(self, seconds):
        out, end = b"", time.time() + seconds
        while time.time() < end:
            out += self.rd()
        return out

    def send(self, line):
        self.s.write(line.encode() + b"\r")

    def shell(self):
        """From the log to a quiet shell: no echo, no prompt."""
        self.send("")
        self.send("shell")
        self.read_for(1.5)
        self.send("stty -echo; PS1=")
        self.read_for(1.0)

    def leave(self):
        self.send("stty echo; exit")
        self.read_for(0.5)

    def run(self, cmd, seconds=None, show=False):
        """One command line; what it printed and its exit status (None: no
        end within the time). show: prints as it comes, and waits for ever."""
        self.n += 1
        mark = "DONE_%d_%d" % (os.getpid(), self.n)
        end = re.compile(mark.encode() + rb"=(\d+)")
        self.send("%s; echo %s=$?" % (cmd, mark))
        out, shown = b"", 0
        until = None if show else time.time() + (T if seconds is None else seconds)
        while until is None or time.time() < until:
            out += self.rd()
            m = end.search(out)
            if show:
                # whole lines only, and never the mark's own line
                upto = out.rfind(b"\n", 0, m.start() if m else len(out)) + 1
                sys.stdout.write(text(out[shown:upto]))
                sys.stdout.flush()
                shown = max(shown, upto)
            if m:
                return text(out[:m.start()]), int(m.group(1))
        return text(out), None

    def put(self, local, remote):
        with open(local, "rb") as f:
            data = f.read()
        want = hashlib.sha256(data).hexdigest()
        lines = base64.encodebytes(data).decode().splitlines()
        self.run("mkdir -p '%s'; rm -f '%s.b64'" % (os.path.dirname(remote) or ".", remote), 10)
        for i in range(0, len(lines), 8):
            for l in lines[i:i + 8]:
                self.send("echo %s >> '%s.b64'" % (l, remote))
            time.sleep(0.25)
            if i % 400 == 0 and len(lines) > 400:
                print("  %d %%" % (100 * i // len(lines)), flush=True)
        out, _ = self.run("base64 -d '%s.b64' > '%s'; rm -f '%s.b64'; sha256sum '%s' | cut -c1-64" %
                          (remote, remote, remote, remote), 60)
        got = out.split()[-1] if out.split() else ""
        ok = got == want
        print("%s -> %s: %d bytes, %s" % (local, remote, len(data),
                                          "SHA-256 as here" if ok else "NOT the same on the iPod"))
        return ok


def text(b):
    return b.decode(errors="replace").replace("\r", "")


def main():
    a = sys.argv[1:]
    if not a or a[0] not in ("log", "sh", "put", "try") or (a[0] != "log" and len(a) < 2):
        sys.exit(__doc__)
    ipod = Ipod()
    if a[0] == "log":
        ipod.send("")
        ipod.send("exit")      # in case a shell was left open on the port
        ipod.send("log")
        sys.stdout.write(text(ipod.read_for(float(a[1]) if len(a) > 1 else 4)))
        return 0
    ipod.shell()
    try:
        if a[0] == "sh":
            status = 0
            for cmd in a[1:]:
                out, status = ipod.run(cmd)
                print("$ " + cmd)
                if out.strip():
                    print(out.rstrip())
                if status is None:
                    print("(no end of the command after %.0f s; T=... waits longer)" % T)
            return 1 if status is None else status
        if a[0] == "put":
            dest = a[2] if len(a) > 2 else "/tmp/" + os.path.basename(a[1])
            return 0 if ipod.put(a[1], dest) else 1
        # try
        dest = "/tmp/" + os.path.basename(a[1])
        if not ipod.put(a[1], dest):
            return 1
        args = " ".join("'%s'" % x.replace("'", "'\\''") for x in a[2:])
        print("Running %s on the iPod (Home there, or Ctrl+C here, ends it)..." % dest, flush=True)
        try:
            _, status = ipod.run("chmod +x '%s'; %s; '%s' %s" % (dest, PAUSE_HOME, dest, args), show=True)
        except KeyboardInterrupt:
            ipod.s.write(b"\x03")
            ipod.read_for(0.5)
            status = 130
        ipod.run(RESUME_HOME, 5)
        print("Ended with status %s." % status)
        return status or 0
    finally:
        ipod.leave()


if __name__ == "__main__":
    sys.exit(main())
