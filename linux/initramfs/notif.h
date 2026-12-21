/* SPDX-License-Identifier: GPL-2.0 */
/*
 * notif.h: the phone's notifications (linux/docs/NOTIFS.md), what the
 * programs that deal with them share:
 *   - btnotif (bt/btnotif.c) receives them over Bluetooth, keeps the last
 *     NOTIF_MAX in NOTIF_FILE and shows each new one as a banner at the top
 *     of the screen;
 *   - the Notifications app (perso/apps/notifications.c) lists them;
 *   - every program that draws the whole screen (ui.h's ui_flush(),
 *     term.c) leaves the banner's rows alone while it is shown.
 *
 * NOTIF_FILE, newest first, one notification a line, four fields cut by a
 * tab (no tab or line end inside a field; UTF-8):
 *   TIME \t APP \t TITLE \t TEXT
 * It is in /tmp, a tmpfs: RAM only, gone at restart. Removing it empties
 * the list.
 *
 * NOTIF_STATE, one line, while btnotif runs: "waiting", or "linked
 * ADDRESS" while a phone is connected.
 */
#ifndef NOTIF_H
#define NOTIF_H
#include <sys/stat.h>
#include <time.h>

#ifndef NOTIF_DIR		/* another one for tests on a PC */
#define NOTIF_DIR    "/tmp"
#endif
#define NOTIF_FILE   NOTIF_DIR "/notifs"
#define NOTIF_STATE  NOTIF_DIR "/notif-state"
#define NOTIF_MAX    20

/* the most bytes of each field (UTF-8, cut between letters) */
#define NOTIF_TIME   8
#define NOTIF_APP    40
#define NOTIF_TITLE  120
#define NOTIF_TEXT   600

/* While BANNER_FILE exists, and for BANNER_LIFE seconds at most after it
 * was written (should btnotif stop meanwhile), the top BANNER_H rows of the
 * screen are btnotif's: the others do not copy theirs there. btnotif puts
 * back what it covered. */
#define BANNER_FILE  NOTIF_DIR "/notif-banner"
#define BANNER_H     80
#define BANNER_LIFE  8

static inline int banner_rows(void)
{
	struct stat st;

	return stat(BANNER_FILE, &st) == 0 && time(NULL) - st.st_mtime < BANNER_LIFE ? BANNER_H : 0;
}
#endif
