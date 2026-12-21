#!/bin/sh
# SPDX-License-Identifier: MIT
# Put a Linux bundle on the iPod as iOS/linux.bin, the file the Linux Home
# tile starts (a NanoApps app: apps/linux of Shimku/NanoApps, branch
# claude/os-tiles). Plain file copies onto the mounted iPod, nothing else.
#
#   sh perso/copy-to-ipod.sh BUNDLE [IPOD]
#
# If the Bluetooth chip's patch, bcm2076b1_patchram.hcd, is in BUNDLE's
# folder (perso/get-bt-patch.py puts it there), it goes to the iPod's iOS
# folder too: "bt on" needs it there for the radio to work. So do the
# Bluetooth pairings, nanopen-bt-keys.tar (perso/pc/bt-keys.py puts it
# there): "bt on" brings them back at each start.
# IPOD is where the iPod's disk is mounted: /mnt/nanoapps-ipod, where
# NanoApps' "./start remount" puts it, unless given. Before it copies, it
# checks that IPOD is an iPod's disk with room for the files. A different
# file of the same name already there is saved first, in
# ~/nano7-tests/ipod-originals/perso/<time>/ (IPOD_ORIGINALS for another
# place). Each copy is read back and compared.
# For tests only: IPOD_TEST_DIR=1 accepts a plain folder as the iPod.
set -u

die() {
	echo "STOPPED: $*"
	exit 1
}

sha() { sha256sum "$1" | cut -d' ' -f1; }

[ $# -ge 1 ] && [ $# -le 2 ] || die "usage: sh perso/copy-to-ipod.sh BUNDLE [IPOD]"
SRC=$1
IPOD=${2:-/mnt/nanoapps-ipod}
SAVE=${IPOD_ORIGINALS:-$HOME/nano7-tests/ipod-originals}/perso/$(date +%Y%m%d-%H%M%S)
SPARE_KB=10240
PATCH=bcm2076b1_patchram.hcd
KEYS=nanopen-bt-keys.tar

[ -f "$SRC" ] || die "no $SRC (make builds build/linux.bin)"
[ -d "$IPOD" ] || die "$IPOD is not there. Mount the iPod first (NanoApps: ./start remount)."
if [ "${IPOD_TEST_DIR:-}" != 1 ]; then
	mountpoint -q "$IPOD" || die "nothing is mounted at $IPOD (NanoApps: ./start remount)"
fi
[ -d "$IPOD/iPod_Control" ] || die "$IPOD has no iPod_Control folder: not an iPod's disk"

# put FILE NAME: FILE onto the iPod as iOS/NAME
put() {
	dest=$IPOD/iOS/$2
	want=$(sha "$1")
	if [ -f "$dest" ] && [ "$(sha "$dest")" = "$want" ]; then
		echo "iOS/$2 on the iPod is already this file."
		return 0
	fi
	need=$(( $(wc -c < "$1") / 1024 + SPARE_KB ))
	free=$(df -Pk "$IPOD" | awk 'NR == 2 { print $4 }')
	[ "$free" -ge "$need" ] || die "not enough room on the iPod: $free KB free, $need KB wanted"
	if [ -f "$dest" ]; then
		mkdir -p "$SAVE" || die "cannot make $SAVE"
		cp "$dest" "$SAVE/$2" || die "cannot save the iPod's $2"
		[ "$(sha "$SAVE/$2")" = "$(sha "$dest")" ] || die "the saved $2 does not match"
		echo "The iPod's $2 is saved in $SAVE"
	fi
	mkdir -p "$IPOD/iOS" || die "cannot write to $IPOD (mounted read-only? NanoApps: ./start fsck)"
	rm -f "$dest.part"
	cp "$1" "$dest.part" || { rm -f "$dest.part"; die "the copy of $2 failed; the iPod is as it was"; }
	mv -f "$dest.part" "$dest" || die "cannot name the copy $2"
	sync
	[ "$(sha "$dest")" = "$want" ] || die "iOS/$2 on the iPod does not read back the same"
	echo "Copied to $dest ($(( $(wc -c < "$1") / 1024 )) KB)."
}

put "$SRC" linux.bin
if [ -f "$(dirname "$SRC")/$PATCH" ]; then
	put "$(dirname "$SRC")/$PATCH" $PATCH
elif [ -f "$IPOD/iOS/$PATCH" ]; then
	echo "iOS/$PATCH is on the iPod already."
else
	echo "No $PATCH beside the bundle: Bluetooth will start without its radio"
	echo "(perso/get-bt-patch.py reads the patch out of the iPod)."
fi
if [ -f "$(dirname "$SRC")/$KEYS" ]; then
	put "$(dirname "$SRC")/$KEYS" $KEYS
fi
echo "To take them off again: delete those files from the iPod's iOS folder."
echo "PERSO_COPY_OK"
