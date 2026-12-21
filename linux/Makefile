# NanoPen: Linux for the iPod nano 7G, with only what the home screen and the
# Bluetooth need. Taken from OSoniPodNano-perso (itself from Shimku's
# OSoniPodNano): same kernel, same drivers, same Bluetooth; without Android,
# Sailfish, Chat, Music, Story, Paint and the test suites.
#   make        -> build/linux.bin, the iPod's iOS/linux.bin
#   make copy   -> onto the mounted iPod (perso/copy-to-ipod.sh; IPOD=...
#                  if it is not at /mnt/nanoapps-ipod)
#   make run    -> boot it in NanoEmu (NANOEMU=..., set up as in
#                  OSoniPodNano-perso's INSTALLATION.md)
# Sources are downloaded at build time at fixed versions and checked
# against their SHA-256; nothing from them is kept in this repository.
# Set LINUX_DL to a folder that already has the tarballs to skip downloads.
# PERSO_ARGS: added to the kernel command line. nobt: Bluetooth stays off
# at start-up (initramfs/init); nano7_bt.tx_dma=0: no DMA for the
# Bluetooth chip (slow; nano7-bt.c).
CROSS   ?= arm-none-eabi-
OUT     ?= $(CURDIR)/build
DL      ?= $(if $(LINUX_DL),$(LINUX_DL),$(OUT)/dl)
NANOEMU ?= $(CURDIR)/third_party/NanoEmu
QEMU    ?= $(NANOEMU)/emulator/build/qemu-system-arm
JOBS    ?= $(shell nproc 2>/dev/null || echo 4)
CTL     ?= $(OUT)/console-in.txt
IPOD    ?=
PERSO_ARGS ?=

# Your own values: .env (see .env.example), else these. They reach the iPod
# as /etc/nanopen.env, read by bt (the name), bt-phone (PIN, visibility),
# the Music tile (the phone) and bt (NANOPEN_NOTIFS: btnotif or not).
# NANOPEN_LANG: the language of the screen, lang/NANOPEN_LANG.txt, built in
# (tools/lang.py makes build/lang.h and /etc/nanopen-lang of it).
-include $(CURDIR)/.env
NANOPEN_BT_NAME    ?= iPod nano
NANOPEN_BT_PIN     ?= 0000
NANOPEN_BT_VISIBLE ?= 180
NANOPEN_PHONE      ?=
NANOPEN_NOTIFS     ?= 1
NANOPEN_LANG       ?= en

LINUX_VER     := 6.18.65
LINUX_SHA256  := c92606f956f09dc50b5a0e2af9e86763fce27ada1647de97f8d1ac8cfc95801d
LINUX_URL     := https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$(LINUX_VER).tar.xz
BUSYBOX_VER   := 1.37.0
BUSYBOX_SHA256:= 3311dff32e746499f4df0d5df04d7eb396382d7e108bb9250e7b519b837043a4
BUSYBOX_URL   := https://busybox.net/downloads/busybox-$(BUSYBOX_VER).tar.bz2
MUSL_VER      := 1.2.5
MUSL_SHA256   := a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4
MUSL_URL      := https://musl.libc.org/releases/musl-$(MUSL_VER).tar.gz

KSRC    := $(OUT)/linux-$(LINUX_VER)
# the touch screen's SPI transport, from iOSOniPodNano (MIT, nfzerox)
TOUCH   := $(CURDIR)/vendor/iOSOniPodNano
KOUT    := $(OUT)/kernel
# A fixed build time and number, so the same sources give the same
# linux.bin byte for byte (it is in `uname -v` and the initramfs dates).
BUILD_TIME ?= 2026-11-29T00:00:00Z
BBSRC   := $(OUT)/busybox-$(BUSYBOX_VER)
MUSLSRC := $(OUT)/musl-$(MUSL_VER)
SYSROOT := $(OUT)/sysroot
KMAKE   := $(MAKE) -C $(KSRC) O=$(KOUT) ARCH=arm CROSS_COMPILE=$(CROSS) -j$(JOBS) \
           KBUILD_BUILD_USER=nano7 KBUILD_BUILD_HOST=nanopen \
           KBUILD_BUILD_VERSION=1 KBUILD_BUILD_TIMESTAMP=$(BUILD_TIME)
UCC     := $(CURDIR)/tools/musl-cc

.DEFAULT_GOAL := all

# ---- building on macOS ----
# The kernel's host programs need Linux headers macOS lacks: <elf.h> (musl's
# own copy, MIT, from the musl source this build downloads anyway),
# <byteswap.h> and two Linux-only names (tools/macos), and macOS's uuid_t
# kept out of modpost's way. Also needed there (Homebrew): GNU make 4 (gmake)
# and GNU sed and install first on PATH (gnu-sed, coreutils), and meson for
# the Bluetooth userland's glib. On Linux none of this applies.
ifeq ($(shell uname -s),Darwin)
HOSTINC := $(OUT)/hostinc
HOST_PREREQ := $(HOSTINC)/elf.h
export HOSTCFLAGS := -I$(HOSTINC) -I$(CURDIR)/tools/macos -include $(CURDIR)/tools/macos/darwin-host.h \
                     -D_UUID_T -D__GETHOSTUUID_H
$(HOSTINC)/elf.h: $(OUT)/.src-musl
	mkdir -p $(HOSTINC)
	cp $(MUSLSRC)/include/elf.h $@
endif

$(shell mkdir -p $(OUT))

# ---- downloads (checked) ----
# $(call fetch,URL,SHA256[,local name])
define fetch
	@mkdir -p $(DL)
	@[ -f $(DL)/$(or $(3),$(notdir $(1))) ] || curl -fL --retry 3 -o $(DL)/$(or $(3),$(notdir $(1))).part $(1)
	@[ -f $(DL)/$(or $(3),$(notdir $(1))) ] || mv $(DL)/$(or $(3),$(notdir $(1))).part $(DL)/$(or $(3),$(notdir $(1)))
	echo "$(2)  $(DL)/$(or $(3),$(notdir $(1)))" | sha256sum -c -
endef

$(OUT)/.src-linux: kernel/0001-arm-add-mach-nano7.patch kernel/0002-usb-dwc2-s5l8740-params.patch \
  kernel/0003-bluetooth-btbcm-features-optional.patch $(HOST_PREREQ)
	$(call fetch,$(LINUX_URL),$(LINUX_SHA256))
	rm -rf $(KSRC) && tar -C $(OUT) -xf $(DL)/linux-$(LINUX_VER).tar.xz
	cp -r kernel/arch $(KSRC)/
	cp $(TOUCH)/n31_touch_transport.c $(TOUCH)/IOS7LeoTouchTransport.h $(KSRC)/arch/arm/mach-nano7/
	patch -d $(KSRC) -p1 < kernel/0001-arm-add-mach-nano7.patch
	patch -d $(KSRC) -p1 < kernel/0002-usb-dwc2-s5l8740-params.patch
	patch -d $(KSRC) -p1 < kernel/0003-bluetooth-btbcm-features-optional.patch
	touch $@

$(OUT)/.src-busybox:
	$(call fetch,$(BUSYBOX_URL),$(BUSYBOX_SHA256))
	rm -rf $(BBSRC) && tar -C $(OUT) -xf $(DL)/busybox-$(BUSYBOX_VER).tar.bz2
	touch $@

$(OUT)/.src-musl:
	$(call fetch,$(MUSL_URL),$(MUSL_SHA256))
	rm -rf $(MUSLSRC) && tar -C $(OUT) -xf $(DL)/musl-$(MUSL_VER).tar.gz
	touch $@

# ---- userland: musl (static) + busybox ----
$(SYSROOT)/lib/libc.a: $(OUT)/.src-musl $(OUT)/.src-linux
	cd $(MUSLSRC) && CC="$(CROSS)gcc -march=armv7-a -marm -mfloat-abi=soft" \
	  AR=$(CROSS)ar RANLIB=$(CROSS)ranlib ./configure --target=arm-linux-musleabi \
	  --prefix=$(SYSROOT) --disable-shared \
	  LIBCC="$$($(CROSS)gcc -march=armv7-a -mfloat-abi=soft -print-libgcc-file-name)" >/dev/null
	$(MAKE) -C $(MUSLSRC) -j$(JOBS) >/dev/null && $(MAKE) -C $(MUSLSRC) install >/dev/null
	$(MAKE) -C $(KSRC) O=$(OUT)/hdr ARCH=arm headers >/dev/null
	cp -r $(OUT)/hdr/usr/include/. $(SYSROOT)/include/

$(BBSRC)/busybox: $(SYSROOT)/lib/libc.a $(OUT)/.src-busybox busybox.config
	$(MAKE) -C $(BBSRC) defconfig >/dev/null
	cd $(BBSRC) && while read -r l; do k=$${l%%=*}; k=$${k#\# }; k=$${k%% *}; \
	  sed -i "/^$$k=/d; /^# $$k is not set/d" .config; echo "$$l" >> .config; done < $(CURDIR)/busybox.config
	$(MAKE) -C $(BBSRC) oldconfig </dev/null >/dev/null
	SYSROOT=$(SYSROOT) CROSS=$(CROSS) $(MAKE) -C $(BBSRC) CROSS_COMPILE=$(CROSS) CC=$(UCC) -j$(JOBS) >/dev/null

# the kernel's 8x8 font (GPL-2.0), for term and the screen programs
$(OUT)/font8x8.h: $(OUT)/.src-linux
	python3 tools/font2h.py $(KSRC)/lib/fonts/font_8x8.c > $@

# the on-screen text in NANOPEN_LANG. Run each time (NANOPEN_LANG may come
# from the command line); the files change only when the text does, so
# nothing is rebuilt for nothing.
$(OUT)/lang.h: FORCE_KCHECK
	@mkdir -p $(OUT)
	@python3 tools/lang.py '$(NANOPEN_LANG)' $@ $(OUT)/nanopen-lang
$(OUT)/nanopen-lang: $(OUT)/lang.h

$(OUT)/term: initramfs/term.c initramfs/notif.h $(OUT)/lang.h $(OUT)/font8x8.h $(SYSROOT)/lib/libc.a
	SYSROOT=$(SYSROOT) CROSS=$(CROSS) $(UCC) -O2 -Wall -I$(OUT) -o $@ $<

# the Settings tile (USB serial console and Bluetooth switches)
$(OUT)/settings: initramfs/settings.c initramfs/ui.h initramfs/notif.h $(OUT)/lang.h $(OUT)/font8x8.h $(SYSROOT)/lib/libc.a
	SYSROOT=$(SYSROOT) CROSS=$(CROSS) $(UCC) -O2 -Wall -Wextra -I$(OUT) -o $@ $<

# ---- the home screen and the programs of perso/ ----
#   perso/home.c        -> /bin/launcher (initramfs/init starts it)
#   perso/apps/NAME.c   -> /apps/NAME  a program with the screen (ui.h)
#   perso/tools/NAME.c  -> /bin/NAME   a program without, for the shell
#   perso/scripts/NAME  -> /bin/NAME   a shell script
#   perso/template/NAME.c: an app to copy; built so that it is known to
#   compile, left out of linux.bin
PERSO_APPS      := $(patsubst perso/apps/%.c,%,$(wildcard perso/apps/*.c))
PERSO_TOOLS     := $(patsubst perso/tools/%.c,%,$(wildcard perso/tools/*.c))
PERSO_SCRIPTS   := $(notdir $(wildcard perso/scripts/*))
PERSO_TEMPLATES := $(patsubst perso/template/%.c,$(OUT)/template/%,$(wildcard perso/template/*.c))
PERSO_BINS := $(OUT)/home $(addprefix $(OUT)/apps/,$(PERSO_APPS)) $(addprefix $(OUT)/tools/,$(PERSO_TOOLS))
PERSO_CC   := SYSROOT=$(SYSROOT) CROSS=$(CROSS) $(UCC) -O2 -Wall -Wextra -I$(OUT) -Iinitramfs -Iperso

$(OUT)/home: perso/home.c initramfs/ui.h initramfs/notif.h $(OUT)/lang.h $(OUT)/font8x8.h $(SYSROOT)/lib/libc.a
	$(PERSO_CC) -o $@ $<
	$(CROSS)strip $@

$(OUT)/tools/%: perso/tools/%.c perso/l2cap.h $(SYSROOT)/lib/libc.a
	mkdir -p $(OUT)/tools
	$(PERSO_CC) -o $@ $<
	$(CROSS)strip $@

$(OUT)/apps/%: perso/apps/%.c perso/l2cap.h initramfs/ui.h initramfs/notif.h $(OUT)/lang.h $(OUT)/font8x8.h $(SYSROOT)/lib/libc.a
	mkdir -p $(OUT)/apps
	$(PERSO_CC) -o $@ $<
	$(CROSS)strip $@

$(OUT)/template/%: perso/template/%.c perso/l2cap.h initramfs/ui.h initramfs/notif.h $(OUT)/lang.h $(OUT)/font8x8.h $(SYSROOT)/lib/libc.a
	mkdir -p $(OUT)/template
	$(PERSO_CC) -o $@ $<
	$(CROSS)strip $@

include bt/bt.mk

# /etc/nanopen.env on the iPod, from .env; checked here, not on the iPod
$(OUT)/nanopen.env: Makefile $(wildcard .env)
	@n='$(NANOPEN_BT_NAME)'; p='$(NANOPEN_BT_PIN)'; v='$(NANOPEN_BT_VISIBLE)'; \
	[ -n "$$n" ] && [ $${#n} -le 32 ] || { echo ".env: NANOPEN_BT_NAME: 1 to 32 characters"; exit 1; }; \
	echo "$$p" | grep -Eq '^[0-9]{4,16}$$' || { echo ".env: NANOPEN_BT_PIN: 4 to 16 digits"; exit 1; }; \
	echo "$$v" | grep -Eq '^[0-9]{1,5}$$' || { echo ".env: NANOPEN_BT_VISIBLE: seconds, a whole number"; exit 1; }; \
	f='$(NANOPEN_PHONE)'; [ -z "$$f" ] || echo "$$f" | grep -Eq '^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$$' || \
	  { echo ".env: NANOPEN_PHONE: an address like 12:34:56:78:9A:BC, or nothing"; exit 1; }; \
	o='$(NANOPEN_NOTIFS)'; [ "$$o" = 0 ] || [ "$$o" = 1 ] || { echo ".env: NANOPEN_NOTIFS: 0 or 1"; exit 1; }; \
	printf "NANOPEN_BT_NAME='%s'\nNANOPEN_BT_PIN=%s\nNANOPEN_BT_VISIBLE=%s\nNANOPEN_PHONE=%s\nNANOPEN_NOTIFS=%s\n" \
	  "$$n" "$$p" "$$v" "$$f" "$$o" > $@
	@echo "nanopen.env: $$(tr '\n' ' ' < $@)"

$(OUT)/initramfs.list: initramfs/files.list initramfs/init $(BBSRC)/busybox $(OUT)/term $(OUT)/settings \
  $(PERSO_BINS) $(addprefix perso/scripts/,$(PERSO_SCRIPTS)) \
  initramfs/usbserial initramfs/usbconsole initramfs/nano-shot $(BT_DEPS) $(OUT)/nanopen.env $(OUT)/nanopen-lang Makefile
	sed "s#@NANOPENENV@#$(OUT)/nanopen.env#; s#@NANOPENLANG@#$(OUT)/nanopen-lang#; s#@SETTINGS@#$(OUT)/settings#; s#@USBSERIAL@#$(CURDIR)/initramfs/usbserial#; s#@USBCONSOLE@#$(CURDIR)/initramfs/usbconsole#; s#@NANOSHOT@#$(CURDIR)/initramfs/nano-shot#; s#@LAUNCHER@#$(OUT)/home#; s#@BUSYBOX@#$(BBSRC)/busybox#; s#@INIT@#$(CURDIR)/initramfs/init#; s#@TERM@#$(OUT)/term#" initramfs/files.list > $@.tmp
	! grep -n '^[^#]*@[A-Z0-9]*@' $@.tmp
	for s in $(PERSO_SCRIPTS); do echo "file /bin/$$s $(CURDIR)/perso/scripts/$$s 755 0 0"; done >> $@.tmp
	for a in $(PERSO_APPS); do echo "file /apps/$$a $(OUT)/apps/$$a 755 0 0"; done >> $@.tmp
	for t in $(PERSO_TOOLS); do echo "file /bin/$$t $(OUT)/tools/$$t 755 0 0"; done >> $@.tmp
	mv $@.tmp $@
	$(BT_LIST) >> $@

# ---- kernel (initramfs built in) ----
$(KOUT)/.config: $(OUT)/.src-linux kernel/nano7.config perso/perso.config $(OUT)/initramfs.list
	mkdir -p $(KOUT)
	cat kernel/nano7.config perso/perso.config > $(KOUT)/nano7.fragment
	echo 'CONFIG_INITRAMFS_SOURCE="$(OUT)/initramfs.list"' >> $(KOUT)/nano7.fragment
	echo 'CONFIG_INITRAMFS_COMPRESSION_NONE=y' >> $(KOUT)/nano7.fragment
	$(KMAKE) KCONFIG_ALLCONFIG=$(KOUT)/nano7.fragment allnoconfig >/dev/null

$(KOUT)/arch/arm/boot/zImage: $(KOUT)/.config $(wildcard kernel/arch/arm/mach-nano7/* kernel/arch/arm/mach-nano7/*/*) $(OUT)/initramfs.list $(PERSO_BINS) FORCE_KCHECK
	python3 tools/check_nand_ro.py kernel/arch/arm/mach-nano7/nand.c
	cp -r kernel/arch $(KSRC)/
	cp $(TOUCH)/n31_touch_transport.c $(TOUCH)/IOS7LeoTouchTransport.h $(KSRC)/arch/arm/mach-nano7/
	$(KMAKE) zImage
	python3 tools/check_usb_gadget.py $(KOUT)/.config

PERSO_CMDLINE := rdinit=/init panic=10 oops=panic$(if $(strip $(PERSO_ARGS)), $(strip $(PERSO_ARGS)))
$(OUT)/nano7.dtb: nano7.dts Makefile $(KOUT)/arch/arm/boot/zImage
	sed -e 's#rdinit=/init panic=10 oops=panic#$(PERSO_CMDLINE)#' nano7.dts > $(OUT)/nano7.dts
	grep -q "$(PERSO_CMDLINE)\"" $(OUT)/nano7.dts
	$(KOUT)/scripts/dtc/dtc -I dts -O dtb -o $@ $(OUT)/nano7.dts

$(OUT)/shim.bin: shim.S shim.c shim.ld pack_linux.py
	$(CROSS)gcc -mcpu=cortex-a5 -marm -mfloat-abi=soft -Os -ffreestanding -nostdlib -Wall \
	  -DDTB_PA=0x09f00000 -DZIMAGE_PA=0x09001000 -DSHIM_STACK=0x0bdfc000 \
	  -T shim.ld -o $(OUT)/shim.elf shim.S shim.c $$($(CROSS)gcc -mcpu=cortex-a5 -mfloat-abi=soft -print-libgcc-file-name)
	$(CROSS)objcopy -O binary $(OUT)/shim.elf $@

$(OUT)/linux.bin: $(OUT)/shim.bin $(KOUT)/arch/arm/boot/zImage $(OUT)/nano7.dtb pack_linux.py
	python3 pack_linux.py $(OUT)/shim.bin $(KOUT)/arch/arm/boot/zImage $(OUT)/nano7.dtb $@

all: $(OUT)/linux.bin $(PERSO_TEMPLATES)

copy: $(OUT)/linux.bin
	sh perso/copy-to-ipod.sh $< $(IPOD)

run: $(OUT)/linux.bin
	touch $(CTL)
	NANO7_CTL_FILE=$(CTL) $(QEMU) -M nano7,entry=0x0a000000,cpsr=0xd3 \
	  -device loader,file=$<,addr=0x0a000000,force-raw=on $(EMU_ARGS)

clean:
	rm -rf $(OUT)

.PHONY: all copy run clean FORCE_KCHECK
FORCE_KCHECK:
