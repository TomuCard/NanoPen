// SPDX-License-Identifier: GPL-2.0
/*
 * settings: the Settings tile. Two settings, both off at every start:
 *   - the USB serial console (usbserial on/off), its status line is
 *     "usbserial status", read again every second;
 *   - Bluetooth ("bt"): the switch turns it on or off (NanoPen: it is
 *     already on after start-up when the chip's patch is on the iPod),
 *     Sound adds the headphone sound ("bt audio on/off", its programs are
 *     only unpacked into RAM while it is on), Scan looks for devices for
 *     8 s, a tap on a found device pairs with it and connects (or
 *     connects / disconnects a paired one). Up to eight devices are
 *     listed, connected and paired ones first.
 * Everything is one vertical list (initramfs/ui.h, ui_list): a tap, or
 * Volume + / - then Play/pause, works the line. Home goes back.
 */
#include <errno.h>
#include <poll.h>
#include <signal.h>

#include "ui.h"

#define C_BG     0xff0d1117u
#define C_BAR    0xff161b22u
#define C_CARD   0xff1c2430u
#define C_TEXT   0xffe6edf3u
#define C_DIM    0xff8b949eu
#define C_ON     0xff2ea043u
#define C_OFF    0xff484f58u
#define C_NOTE   0xffffd040u

static volatile sig_atomic_t paused, resumed;
static char status[96] = "", note[96] = "";

static void on_sig(int s)
{
	if (s == SIGUSR1)
		paused = 1;
	else {
		paused = 0;
		resumed = 1;
	}
}

/* runs "PROG ARG", keeps its last line of output in out and logs the
 * output; the once-a-second "status" polls are logged only on a change,
 * so they do not flood the console (where tests and the USB log read) */
static int run(const char *prog, const char *arg, char *out, size_t n)
{
	char cmd[96], l[128], old[128];
	int quiet = !strcmp(arg, "status");
	FILE *p;
	int st;

	snprintf(old, sizeof(old), "%s", out);

	snprintf(cmd, sizeof(cmd), "%s %s 2>&1", prog, arg);
	p = popen(cmd, "r");
	if (!p) {
		snprintf(out, n, "%s: %s", prog, strerror(errno));
		return -1;
	}
	out[0] = 0;
	while (fgets(l, sizeof(l), p)) {
		l[strcspn(l, "\r\n")] = 0;
		if (l[0]) {
			snprintf(out, n, "%.*s", (int)n - 1, l);
			if (!quiet)
				printf("settings: %s\n", l);
		}
	}
	if (quiet && strcmp(old, out))
		printf("settings: %s\n", out);
	st = pclose(p);
	fflush(stdout);
	return st;
}

static int usbserial(const char *arg, char *out, size_t n)
{
	return run("usbserial", arg, out, n);
}

/* ---- Bluetooth ---- */
#define ROWS 8

struct btdev {
	char addr[18], name[40];
	int paired, connected;
};
static struct btdev devs[ROWS];
static int ndevs;
static char bt_status[96] = "", bt_note[96] = "", bt_audio[32] = "";

static int bt_is_on(void)
{
	return !strncmp(bt_status, "bt: on", 6);
}

static int bt_audio_on(void)
{
	return !strcmp(bt_audio, "bt: sound on");
}

static void bt_devices(void)
{
	struct btdev all[16];
	char l[160];
	FILE *p;
	int n = 0, i, k;

	ndevs = 0;
	if (!bt_is_on() || !(p = popen("bt devices 2>/dev/null", "r")))
		return;
	while (n < 16 && fgets(l, sizeof(l), p)) {
		char *a = strtok(l, "|\r\n"), *nm = strtok(NULL, "|\r\n"), *pa = strtok(NULL, "|\r\n"),
		     *c = strtok(NULL, "|\r\n");

		if (!a || !c || strlen(a) != 17)
			continue;
		snprintf(all[n].addr, sizeof(all[n].addr), "%s", a);
		snprintf(all[n].name, sizeof(all[n].name), "%s", nm && strcmp(nm, "") ? nm : a);
		all[n].paired = pa && !strcmp(pa, "paired");
		all[n].connected = !strcmp(c, "connected");
		n++;
	}
	pclose(p);
	/* connected first, then paired, then the rest */
	for (k = 2; k >= 0; k--)
		for (i = 0; i < n && ndevs < ROWS; i++)
			if (all[i].connected + all[i].paired == k)
				devs[ndevs++] = all[i];
}

static void bt_refresh(void)
{
	run("bt", "status", bt_status, sizeof(bt_status));
	if (bt_is_on())
		run("bt", "audio", bt_audio, sizeof(bt_audio));
	else
		bt_audio[0] = 0;
	bt_devices();
}

static int is_on(void)
{
	return !strncmp(status, "usbserial: on", 13);
}

/* the lines of the list: what each one is */
enum { R_USB, R_BT, R_SND, R_SCAN, R_DEV };
#define LIST_Y 24
#define LIST_B (VH - 44)	/* the last three lines of the screen are for notes */
static int items[R_DEV + ROWS];
static struct ui_list list = { 0, 0, 0, -1, LIST_Y, LIST_B, 0, 0, 0 };

static void build_items(void)
{
	list.n = 0;
	items[list.n++] = R_USB;
	items[list.n++] = R_BT;
	if (bt_is_on()) {
		items[list.n++] = R_SND;
		items[list.n++] = R_SCAN;
		for (int i = 0; i < ndevs; i++)
			items[list.n++] = R_DEV + i;
	}
	ui_list_fix(&list);
}

/* a small on / off switch at the right of a line */
static void sw(int y, int on, int busy)
{
	int x = VW - 56, w = 44, h = 24;

	ui_round(x, y + 10, w, h, h / 2, busy ? C_DIM : (on ? C_ON : C_OFF));
	ui_round(on ? x + w - h + 3 : x + 3, y + 13, h - 6, h - 6, (h - 6) / 2, 0xffffffffu);
}

/* busy: -1, or the line that is working */
static void draw(int busy)
{
	int on = is_on(), bon = bt_is_on();
	const char *s = status[0] ? status + 11 : "?";
	const char *bs = bt_status[0] ? bt_status + 4 : "off";

	if (paused)
		return;
	build_items();
	ui_rect(0, 0, VW, VH, C_BG);
	for (int i = ui_list_first(&list), y; i < list.n && (y = ui_list_y(&list, i)) < LIST_B; i++) {
		int k = items[i], hi = ui_list_row(&list, i, y), b = busy == i;
		uint32_t dim = hi ? 0xffe0e0e0u : C_DIM;
		const char *name = "", *sub = "";
		char usb[112];
		int w = VW - 16 - 64;	/* beside the switch */

		if (k == R_USB) {
			name = "Console";
			snprintf(usb, sizeof(usb), "câble USB : %s", s);
			sub = b ? "patience..." : usb;
			sw(y, on, b);
		} else if (k == R_BT) {
			name = "Bluetooth";
			sub = b ? "en cours..." : bs;
			sw(y, bon, b);
		} else if (k == R_SND) {
			name = "Son casque";
			sub = b ? "en cours..." : "plus de mémoire";
			sw(y, bt_audio_on(), b);
		} else if (k == R_SCAN) {
			name = "Rechercher";
			sub = b ? "recherche, 8 s..." : "appareils proches, 8 s";
			ui_glyph(VW - 18, y + 18, 0x10, 1, dim);
			w = VW - 16 - 24;
		} else {
			struct btdev *d = &devs[k - R_DEV];
			/* short words: the address is beside it */
			const char *act = d->connected ? "Couper" : (d->paired ? "Connecter" : "Associer");

			name = d->name;
			sub = b ? "en cours..." : d->addr;
			ui_text(VW - 12 - ui_text_w(act, 1), y + 28, act, 1,
				hi ? C_TEXT : d->connected ? C_ON : C_NOTE, 0);
			w = VW - 32;
		}
		ui_text(16, y + 7, name, 2, C_TEXT, w);
		ui_text(16, y + 28, sub, 1, k == R_BT && bon && !b ? (hi ? C_TEXT : C_ON) : dim,
			k >= R_DEV ? 17 * 8 : w);
	}
	ui_list_bar(&list);
	if (list.n * UI_ROW_H - list.scroll < LIST_B - LIST_Y - 64) {
		int y = LIST_Y + list.n * UI_ROW_H - list.scroll + 12;

		if (!bon) {
			y += ui_text_wrap(16, y, "Éteint. Le lien avec un PC en a besoin.", 1, C_DIM, VW - 32, 2);
			y += ui_text_wrap(16, y, "Une fois allumé : Son, pour un casque.", 1, C_DIM, VW - 32, 2);
			ui_text_wrap(16, y, "Associations gardées en mémoire vive seulement.", 1, C_DIM, VW - 32, 2);
		} else if (!ndevs) {
			ui_text_wrap(16, y, bt_audio_on() ? "Rechercher, casque en mode association."
						      : "Son : seulement pour un casque.", 1, C_DIM, VW - 32, 2);
		}
	}
	ui_rect(0, 0, VW, LIST_Y, C_BAR);
	ui_text(8, 8, "Réglages", 1, C_TEXT, 0);
	ui_text(VW - 8 - ui_text_w("Home : retour", 1), 8, "Home : retour", 1, C_DIM, 0);
	ui_rect(0, LIST_B, VW, VH - LIST_B, C_BG);
	if (bt_note[0] || note[0]) {
		const char *n = bt_note[0] ? bt_note : note;

		if (!strncmp(n, "usbserial: ", 11))
			n += 11;
		else if (!strncmp(n, "bt: ", 4))
			n += 4;
		ui_text_wrap(12, LIST_B + 6, n, 1, C_NOTE, VW - 24, 3);
	}
	ui_flush();
}

static void bt_action(int what)
{
	char arg[64];

	bt_note[0] = note[0] = 0;
	if (what == R_BT) {
		run("bt", bt_is_on() ? "off" : "on", bt_note, sizeof(bt_note));
	} else if (what == R_SCAN) {
		run("bt", "scan 8", bt_note, sizeof(bt_note));
	} else if (what == R_SND) {
		run("bt", bt_audio_on() ? "audio off" : "audio on", bt_note, sizeof(bt_note));
	} else {
		struct btdev *d = &devs[what - R_DEV];

		snprintf(arg, sizeof(arg), "%s %s",
			 d->connected ? "disconnect" : (d->paired ? "connect" : "pair"), d->addr);
		run("bt", arg, bt_note, sizeof(bt_note));
	}
	bt_refresh();
}

int main(void)
{
	struct ui_touch t = { 0 };
	unsigned long last;
	int ts, bt, tty, ticks = 0;
	FILE *f;

	if (ui_open() < 0 || (ts = ui_input("touch")) < 0) {
		fprintf(stderr, "settings: no screen or touch\n");
		return 1;
	}
	bt = ui_input("buttons");
	tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	signal(SIGUSR1, on_sig);
	signal(SIGUSR2, on_sig);
	f = fopen("/tmp/term.pid", "w");	/* paint from the serial shell pauses us */
	if (f) {
		fprintf(f, "%d\n", getpid());
		fclose(f);
	}
	usbserial("status", status, sizeof(status));
	bt_refresh();
	printf("settings: ready\n");
	fflush(stdout);
	draw(-1);
	last = ui_ms();
	for (;;) {
		struct pollfd p[2] = { { ts, POLLIN, 0 }, { bt, POLLIN, 0 } };
		struct input_event e;
		int tap = -1, redraw = 0;

		poll(p, bt >= 0 ? 2 : 1, 1000);
		if (resumed) {
			resumed = 0;
			ui_drain(ts);
			ui_drain(bt);
			draw(-1);
			continue;
		}
		while (bt >= 0 && read(bt, &e, sizeof(e)) == sizeof(e)) {
			int i;

			if (paused)
				continue;
			if (e.type == EV_KEY && e.value == 1 && e.code == KEY_HOME) {
				printf("settings: back\n");
				return 0;
			}
			if ((i = ui_list_key(&list, &e, &redraw)) >= 0)
				tap = i;
		}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			int i;

			if (!ui_touch_event(&t, &e) || paused)
				continue;
			if ((i = ui_list_touch(&list, &t, &redraw)) >= 0)
				tap = i;
			t.was = t.down;
		}
		if (paused)
			continue;
		if (tap >= 0 && items[tap] == R_USB) {
			draw(tap);
			bt_note[0] = 0;
			usbserial(is_on() ? "off" : "on", note, sizeof(note));
			usbserial("status", status, sizeof(status));
			ui_drain(ts);
			t.was = t.down = 0;
			draw(-1);
			last = ui_ms();
		} else if (tap >= 0) {
			draw(tap);
			bt_action(items[tap]);
			ui_drain(ts);
			t.was = t.down = 0;
			draw(-1);
			last = ui_ms();
		} else if (ui_ms() - last >= 1000) {
			usbserial("status", status, sizeof(status));
			if (++ticks % 3 == 0 || bt_is_on())
				bt_refresh();
			draw(-1);
			last = ui_ms();
		} else if (redraw) {
			draw(-1);
		}
	}
}
