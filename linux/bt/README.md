# Bluetooth (optional; headphones untested on a real iPod)

Music and the other Linux programs can play to Bluetooth headphones
(A2DP). Off at every start; nothing touches the chip
until it is switched on (Settings tile, or `bt on`).

## Parts

- Kernel: `kernel/arch/arm/mach-nano7/nano7-bt.c` (UART1 with the Broadcom
  BCM2076B1 behind it, the chip's power and reset through the PMU, sending
  by DMA; the header comment says where each step comes from), offered to
  mainline `hci_uart` + `hci_bcm` + `btbcm` through the device tree's
  `bluetooth` node (`nano7.dts`). `kernel/0003-bluetooth-btbcm-features-optional.patch`
  lets set-up go on when the chip does not answer the Broadcom
  "controller features" query (NanoEmu's chip model does not; unknown
  whether the real chip does). Kernel options: `kernel/nano7.config`
  (Bluetooth BR/EDR only, no LE; loop devices and HFS+ for the patch file).
- Chip patch: read at `bt on`, read-only, from an iOS image in the iPod's
  `iOS` folder (`usr/share/firmware/bluetooth/bcm2076b1_patchram.hcd`
  inside it, the file iOS's BlueTool loads); the image is mounted
  read-only through a loop device, the kernel reads the patch through a
  link in RAM, and the image is let go once the chip is set up. Without
  one, the chip runs its ROM code. Nothing is copied or written.
- Programs (`build-userland.sh`, downloads in `sources.txt`, checked by
  SHA-256): D-Bus 1.14.10, BlueZ 5.79 (`bluetoothd`), bluez-alsa 4.3.1
  (`bluealsa`, `bluealsa-cli`) with GLib, SBC, alsa-lib, expat, libffi,
  PCRE2, zlib; all static (musl). Ours: `btpcm.c` (the sound: volume and
  ear-safety ceiling, below), `btaddr.c` (gives the chip the address iOS
  uses if it still has Broadcom's default), `btscan.c` (a scan that keeps
  its D-Bus connection), `btserial.c` (a serial port for a phone) and
  `btmedia.c` (the remote for a phone's music, AVRCP: `docs/MUSIQUE.md`);
  these three are one program under three names, one copy of libdbus. btstack is not used (its licence does not allow
  this use). The programs, 7.6 MB, are one 1.6 MB xz file in the RAM disk
  (`bt.tar.xz`); `bt on` unpacks it into `/tmp/bt/bin` and `bt off`
  deletes that, so with Bluetooth off they cost 1.6 MB (Chat's 42M model
  needs the rest).
- `bt` (shell): `on`, `off`, `status`, `scan [S]`, `devices`, `pair ADDR`,
  `connect ADDR`, `disconnect [ADDR]`. Pairing keys are in
  `/var/lib/bluetooth`, in RAM: gone when Linux ends.
- Settings tile (`initramfs/settings.c`), one vertical list: USB console,
  Bluetooth switch, then while it is on Sound, Scan and a line per device
  (name and address; tap to pair and connect, tap again to disconnect).
- Sound route: while headphones are connected, `bt` starts
  `btpcm | bluealsa-cli open ...` and `/tmp/bt/route` exists;
  `sound/nanosnd.h` then sends programs' sound to the FIFO `/tmp/bt/pcm`
  (48 kHz is resampled to 44.1 kHz) instead of the wired card, and goes
  back to the wired card when the route goes away. `btpcm` applies the
  iPod's volume (the codec level and the headphone mute switch) in
  software and never lets the level above -20 dB, as for the wired output.

## Test

`make bt-test` (about 5 minutes; `tests/bt_emu.py`), NanoEmu with its
BCM2076B1 model and its pretend headphones (`bt-peer=headset`, which
decode the SBC stream into a file): off at start; Settings switch, Scan line
finds the headphones, a tap pairs and connects; pairing keys in RAM and
the iPod's files still read-only; test tones reach the headphones at the
wired volume and never above -20 dB at full volume; after a disconnect
the sound is wired again; off holds the chip in reset, stops the programs
and deletes them; with a made-up patch file in a test iOS image the patch
is sent and launched and the image let go; the flash file never changes.
Screenshots in `$(OUT)/bt-test/shots`. It needs `mkfs.hfsplus` (hfsprogs)
for the patch part.

## On a real iPod (first tried 8 Dec 2026, one iPod with NanoApps only)

Works, with the personal bundle (`perso/`):

- the chip's power-up and reset through the PMU, the UART at 115,200 and
  750,000 baud, and all of Linux's set-up ("BCM2076B1 (002.002.004) build
  0000", then "bt: on");
- the real patch file, 31,103 bytes, as a plain file
  (`iOS/bcm2076b1_patchram.hcd`, read out of the iPod's own system by
  `perso/get-bt-patch.py`): accepted, the chip then says "build 0122";
- the radio, with the patch: a 12 second scan found five devices, and
  `btping` (`perso/tools/btping.c`, L2CAP echo requests) to a computer got
  6 answers out of 6, 151 to 190 ms each (sending from the CPU);
- sending by DMA, once the request number was right. As first written
  (request 4) no transfer ever finished ("TX DMA did not finish in
  500 ms"), the chip got no command and `bt on` ended with "bluetoothd
  found no controller". UART1's TX request is number 8 on this iPod: found
  by hand there (`devmem` on the engine's registers, one HCI command per
  transfer, each request number in turn). With 8 in the driver: four
  starts out of four with the patch, 825 transfers, none given up, the
  patch loaded in 4 s (22 s from the CPU, `nano7_bt.tx_dma=0`), scans
  found devices;
- off and on again, several times: the chip is only reset in between (its
  supplies stay on) and comes up with the patch each time;
- text each way with a computer over one L2CAP channel
  (`perso/tools/btlink.c` on the iPod, `perso/pc/btlink.py` on the
  computer, the computer opening the channel): from the iPod 120,000
  bytes in 2.35 s (49.6 KB/s, sent by DMA); to the iPod 24,000 bytes in
  47.5 s (0.5 KB/s: the UART is read once per 10 ms poll and its FIFO
  holds 16 bytes), nothing lost either way. The channel opened without a
  pairing question, and the computer kept nothing about the iPod.

Does not work:

- the radio without the patch: the chip answers every command, but a scan
  finds nothing and a computer beside it does not see the iPod.
- receiving fast (see above): 0.5 KB/s.
- the other way round, the iPod opening a channel to the computer, when
  the computer is not visible at that moment: refused by the computer
  (it only takes links from devices it knows).

Seen once and not since: in one session, started with Bluetooth on in the
iPod's own system and with the driver still on request 4 (two DMA
transfers had been given up before), the chip set up without the patch
and stopped answering once the patch was started, three tries out of
three from the CPU. A later session started the same way, with request 8,
came up at the first try.

The address: with the patch the chip reports 20:78:A0:0A:AA:AA, which
Linux takes as its own (`btaddr` only gives an address to a chip that
reports Broadcom's default without the patch), so every iPod set up this
way has that same address.

Still not tested: real headphones (pairing, PIN, SBC settings), sound, and
whether 10 ms polling keeps it smooth.
