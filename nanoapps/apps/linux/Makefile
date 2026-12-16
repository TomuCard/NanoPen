# The Linux Home tile: the NanoPen iOS app (../ios/ios.c) built with
# BOOT_TARGET="linux", so it starts /iOS/linux.bin straight away and writes
# nothing to the iPod. Optional: with /iOS/.autoboot set to linux.bin the
# iOS app already starts Linux at power-on.
APP_NAME     := linux
SRCS         := ../ios/ios.c ../ios/ios_logos.c
LV_SURFACE   := 1
EXTRA_CFLAGS += -mno-unaligned-access -I../ios -DBOOT_TARGET=\"linux\"
include ../../sdk/hb_app.mk
