#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Copy the Bluetooth chip's patch out of your own iPod, for Linux on it.

The BCM2076B1 only has a working radio once the patch the iPod's own system
loads into it is there (without it the chip answers commands, and a search
finds nothing). That patch is in the memory of the iPod's system while it
runs. This reads it from there, read-only, the way iOSOniPodNano's
n31/tools/extract_bt_firmware.py does, with NanoApps' memory read (the SCSI
command "./start peek" sends), and writes it to a file on this computer.
Nothing is written to the iPod. The file is Broadcom's and Apple's: keep it
on your own iPod and computer.

  python3 perso/get-bt-patch.py [OUT]

OUT: build/bcm2076b1_patchram.hcd unless given. The iPod is on its own
Home Screen (not in Linux), with NanoApps, on its cable. Asks for the sudo
password (sg_raw needs it). IPOD_DEV=/dev/sdX if the iPod's disk is not found
by itself.

How: the patch is one run of HCI commands, Write_RAM (0xfc4c) records and a
last Launch_RAM (0xfc4e). 512 bytes are read every 16 KB of the system's
memory until a piece of such a run turns up, then the memory around it is
read in full and the run is taken from its first record to its last.
"""
import hashlib, os, subprocess, sys, tempfile

WRITE_RAM, LAUNCH_RAM = 0xFC4C, 0xFC4E
FIRST = bytes.fromhex("4cfc8b00602200")     # Write_RAM, 0x8b bytes, at 0x00226000
RANGE = (0x08000000, 0x08D00000)            # the iPod's system in memory
STEP, BACK, AROUND = 0x4000, 0xA000, 0x14000
FAKE = os.environ.get("PEEK_FAKE")          # tests: a file as the memory from RANGE[0]


def ipod_dev():
    if os.environ.get("IPOD_DEV"):
        return os.environ["IPOD_DEV"]
    out = subprocess.run(["lsblk", "-dno", "NAME,MODEL"], capture_output=True, text=True).stdout
    devs = ["/dev/" + l.split()[0] for l in out.splitlines() if "ipod" in l.lower()]
    if len(devs) != 1:
        sys.exit("No iPod disk found (or more than one). Is the iPod on its Home Screen, "
                 "on its cable? IPOD_DEV=/dev/sdX names it.")
    return devs[0]


def read512(dev, addr, tmp):
    if FAKE:
        with open(FAKE, "rb") as f:
            f.seek(addr - RANGE[0])
            return f.read(512).ljust(512, b"\0")
    a = ["%02x" % ((addr >> s) & 0xFF) for s in (24, 16, 8, 0)]
    data = b""
    for _ in range(3):      # a read now and then comes back all zero
        r = subprocess.run(["sudo", "sg_raw", "-o", tmp, "-r", "512", dev, "c6", "98", "02"] + a,
                           capture_output=True)
        if r.returncode == 0:
            with open(tmp, "rb") as f:
                data = f.read()
            if len(data) == 512 and any(data):
                break
    if len(data) != 512:
        sys.exit("The iPod did not answer the memory read at 0x%08x. Is it on its own "
                 "Home Screen, with NanoApps?" % addr)
    return data


def looks_like_patch(b):
    """Three Write_RAM records in a row, at addresses that follow each other."""
    for i in range(len(b) - 7):
        pos, last, n = i, None, 0
        while pos + 7 <= len(b) and b[pos] == 0x4C and b[pos + 1] == 0xFC and b[pos + 2] >= 4:
            at = int.from_bytes(b[pos + 3:pos + 7], "little")
            if last is not None and at != last:
                break
            last = at + b[pos + 2] - 4
            n += 1
            if n == 3:
                return True
            pos += 3 + b[pos + 2]
    return False


def whole_patch(b, start):
    pos, recs = start, 0
    while pos + 3 <= len(b):
        op, ln = int.from_bytes(b[pos:pos + 2], "little"), b[pos + 2]
        if pos + 3 + ln > len(b):
            return None
        pos += 3 + ln
        recs += 1
        if op == LAUNCH_RAM:
            return b[start:pos] if 100 <= recs <= 500 else None
        if op != WRITE_RAM:
            return None
    return None


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "bcm2076b1_patchram.hcd")
    dev = None if FAKE else ipod_dev()
    if dev:
        subprocess.run(["sudo", "-v"], check=True)
    with tempfile.TemporaryDirectory() as d:
        tmp = os.path.join(d, "peek.bin")
        print("Looking for the Bluetooth patch in the iPod's memory (about a minute)...", flush=True)
        for addr in range(RANGE[0], RANGE[1], STEP):
            if not looks_like_patch(read512(dev, addr, tmp)):
                continue
            base = max(RANGE[0], addr - BACK)
            print("A piece of it at 0x%08x; reading around it..." % addr, flush=True)
            mem = b"".join(read512(dev, a, tmp) for a in range(base, base + AROUND, 512))
            at = mem.find(FIRST)
            while at >= 0:
                patch = whole_patch(mem, at)
                if patch:
                    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
                    with open(out, "wb") as f:
                        f.write(patch)
                    print("The patch: %d bytes from 0x%08x, sha256 %s" %
                          (len(patch), base + at, hashlib.sha256(patch).hexdigest()[:16]))
                    print("Written to %s" % out)
                    print("BT_PATCH_OK")
                    return
                at = mem.find(FIRST, at + 1)
            print("...not a whole patch there, looking further.", flush=True)
    sys.exit("No Bluetooth patch found in the iPod's memory. Nothing was written.")


if __name__ == "__main__":
    main()
