# Bluetooth: the userland (bt/build-userland.sh: D-Bus, BlueZ,
# bluez-alsa and their libraries, downloaded and checked at build time) and
# the two small helpers. Included by the Makefile.
BT_ROOT := $(OUT)/btroot
BT_DEPS := $(OUT)/bt.tar.xz $(OUT)/bt-audio.tar.xz bt/files.list bt/bt bt/dbus.conf \
           bt/main.conf bt/passwd bt/group

$(OUT)/bt-built: bt/build-userland.sh bt/sources.txt $(SYSROOT)/lib/libc.a
	bt/build-userland.sh $(OUT) $(DL) $(SYSROOT) $(CROSS)

$(OUT)/btpcm: bt/btpcm.c sound/nanosnd.h $(SYSROOT)/lib/libc.a
	SYSROOT=$(SYSROOT) CROSS=$(CROSS) $(UCC) -O2 -Wall -Wextra -Isound -o $@ $< -lm
	$(CROSS)strip $@

$(OUT)/btaddr: bt/btaddr.c $(SYSROOT)/lib/libc.a
	SYSROOT=$(SYSROOT) CROSS=$(CROSS) $(UCC) -O2 -Wall -Wextra -o $@ $<
	$(CROSS)strip $@

# btserial: the Bluetooth serial port for a phone (RFCOMM); called as
# btscan, the scan; called as btmedia, the music remote (AVRCP, the
# Music tile); called as btnotif, the phone's notifications (banner and
# list; ui.h for the banner): one program, so one static copy of libdbus.
# Built with libdbus like the rest of the userland (int-sized enums).
BTSERIAL_SRC := bt/btserial.c bt/btscan.c bt/btmedia.c bt/btnotif.c
$(OUT)/btserial: $(BTSERIAL_SRC) bt/btdbus.h initramfs/ui.h initramfs/notif.h perso/l2cap.h $(OUT)/lang.h $(OUT)/font8x8.h $(OUT)/bt-built
	$(OUT)/bttools/arm-linux-musleabi-gcc -O2 -Wall -Wextra -I$(BT_ROOT)/usr/include/dbus-1.0 \
	  -I$(BT_ROOT)/usr/lib/dbus-1.0/include -Iinitramfs -I$(OUT) -o $@ $(BTSERIAL_SRC) -ldbus-1
	$(CROSS)strip $@

# the programs, packed in two archives that bt unpacks into RAM only while
# they are wanted; a 4 MiB xz dictionary keeps unpacking light on the
# iPod's memory.
#   bt.tar.xz        "bt on": D-Bus, bluetoothd and our helpers (links, scans,
#                    the music remote, the notifications)
#   bt-audio.tar.xz  "bt audio on": the sound for headphones
BT_PROGS := $(BT_ROOT)/usr/bin/dbus-daemon $(BT_ROOT)/usr/bin/dbus-send \
            $(BT_ROOT)/usr/libexec/bluetooth/bluetoothd $(OUT)/btaddr $(OUT)/btserial
BT_AUDIO_PROGS := $(BT_ROOT)/usr/bin/bluealsa $(BT_ROOT)/usr/bin/bluealsa-cli $(OUT)/btpcm
$(OUT)/bt.tar.xz: $(OUT)/bt-built $(OUT)/btaddr $(OUT)/btserial
	rm -rf $(OUT)/btpack && mkdir -p $(OUT)/btpack
	cp $(BT_PROGS) $(OUT)/btpack/
	ln -s btserial $(OUT)/btpack/btscan
	ln -s btserial $(OUT)/btpack/btmedia
	ln -s btserial $(OUT)/btpack/btnotif
	tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -C $(OUT)/btpack -cf - . | \
	  xz --check=crc32 --lzma2=preset=9e,dict=4MiB > $@.tmp && mv $@.tmp $@
$(OUT)/bt-audio.tar.xz: $(OUT)/bt-built $(OUT)/btpcm
	rm -rf $(OUT)/btpack-audio && mkdir -p $(OUT)/btpack-audio
	cp $(BT_AUDIO_PROGS) $(OUT)/btpack-audio/
	tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -C $(OUT)/btpack-audio -cf - . | \
	  xz --check=crc32 --lzma2=preset=9e,dict=4MiB > $@.tmp && mv $@.tmp $@

# the lines for initramfs.list
BT_LIST = sed "s|@BT@|$(CURDIR)/bt|g; s|@OUT@|$(OUT)|g; s|@ROOT@|$(BT_ROOT)|g" bt/files.list
