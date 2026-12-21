// SPDX-License-Identifier: GPL-2.0
/*
 * notifications: the last notifications of the phone (the "Notifs" line
 * of the home screen). btnotif (bt/btnotif.c) receives them over Bluetooth
 * from the Android app of android/ and keeps the last 20 in /tmp/notifs
 * (RAM only, initramfs/notif.h); this app lists them, newest first, and
 * follows the file as it changes. linux/docs/NOTIFS.md says how to set the
 * phone up.
 *
 *   list     a tap, or Play/Pause on the highlighted line: the whole
 *            notification. Volume + / -: the highlight. "Effacer", tapped
 *            twice: the list is emptied. Home: back to the home screen.
 *   one      Volume + / -: the newer / older one. A tap or Home: the list.
 */
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/inotify.h>

#include "ui.h"

#define C_BG     0xff0d1117u
#define C_BAR    0xff161b22u
#define C_TEXT   0xffe6edf3u
#define C_DIM    0xff8b949eu
#define C_LIGHT  0xffd0d7deu
#define C_APP    0xff58a6ffu
#define C_ON     0xff3fb950u
#define C_OFF    0xfff85149u
#define C_BTN    0xff21262du

#define BAR_H   32
#define LIST_Y  52		/* below the bar and the link's line */
#define LIST_B  (VH - 28)
#define CLR_X   (VW - 80)	/* "Effacer", in the bar */
#define CLR_W   72
#define CONFIRM_MS 3000

struct notif {
	char time[NOTIF_TIME], app[NOTIF_APP], title[NOTIF_TITLE], text[NOTIF_TEXT];
};

static struct notif notes[NOTIF_MAX];
static int n;
static struct ui_list list = { 0, 0, 0, -1, LIST_Y, LIST_B, 0, 0, 0 };
static int open_one = -1;	/* the one shown whole, or -1: the list */
static int btn_down;
static unsigned long confirm_until;	/* "Effacer" tapped once: "Sûr ?" */
static char link_state[40];	/* NOTIF_STATE's line, or "" */

/* one field of a line of NOTIF_FILE, up to the next tab */
static char *field(char *p, char *to, size_t size)
{
	size_t k = strcspn(p, "\t\n");

	snprintf(to, size, "%.*s", (int)k, p);
	p += k;
	return *p == '\t' ? p + 1 : p;
}

static void load(void)
{
	FILE *f = fopen(NOTIF_FILE, "r");
	char line[2048];

	n = 0;
	while (f && n < NOTIF_MAX && fgets(line, sizeof(line), f)) {
		struct notif *o = &notes[n];
		char *p = line;

		p = field(p, o->time, sizeof(o->time));
		p = field(p, o->app, sizeof(o->app));
		p = field(p, o->title, sizeof(o->title));
		field(p, o->text, sizeof(o->text));
		if (o->title[0] || o->text[0])
			n++;
	}
	if (f)
		fclose(f);
	list.n = n;
	ui_list_fix(&list);
	if (open_one >= n)
		open_one = -1;

	link_state[0] = 0;
	f = fopen(NOTIF_STATE, "r");
	if (f) {
		if (fgets(link_state, sizeof(link_state), f))
			link_state[strcspn(link_state, "\n")] = 0;
		fclose(f);
	}
}

/* the line under the bar: is a phone there? */
static void draw_link(void)
{
	struct stat st;

	if (!strncmp(link_state, "linked", 6)) {
		ui_round(12, 38, 8, 8, 4, C_ON);
		ui_text(26, 38, "Téléphone relié", 1, C_TEXT, 0);
	} else if (link_state[0]) {
		ui_text(12, 38, "En attente du téléphone", 1, C_DIM, 0);
	} else if (stat("/tmp/bt/on", &st)) {
		ui_text(12, 38, "Bluetooth éteint", 1, C_OFF, 0);
	} else {
		ui_text(12, 38, "Réception arrêtée", 1, C_OFF, 0);
	}
	ui_rect(0, LIST_Y - 2, VW, 1, 0xff21262du);
}

static void draw_empty(void)
{
	const char *why;
	struct stat st;

	ui_text_wrap_c(VW / 2, 130, "Aucune notification", 2, C_TEXT, VW - 24, 2);
	if (!strncmp(link_state, "linked", 6))
		why = "Les prochaines s'afficheront ici, et quelques secondes en haut de l'écran.";
	else if (link_state[0])
		why = "Sur le téléphone : appli NanoPen Notifs, choisis iPod nano. Après un redémarrage "
		      "de l'iPod, associe-le de nouveau (voir docs/NOTIFS.md).";
	else if (stat("/tmp/bt/on", &st))
		why = "Allume le Bluetooth : Réglages, Bluetooth.";
	else
		why = "btnotif ne tourne pas : voir /tmp/btnotif.log, ou NANOPEN_NOTIFS dans .env.";
	ui_text_wrap_c(VW / 2, 180, why, 1, C_DIM, VW - 32, 8);
}

static void draw_list(void)
{
	char count[16];

	for (int i = ui_list_first(&list), y; i < list.n && (y = ui_list_y(&list, i)) < LIST_B; i++) {
		const struct notif *o = &notes[i];
		int hi = ui_list_row(&list, i, y);
		int tw = o->time[0] ? ui_text_w(o->time, 1) : 0;
		const char *title = o->title[0] ? o->title : o->text, *body = o->title[0] ? o->text : "";

		ui_text(12, y + 5, o->app[0] ? o->app : "?", 1, hi ? C_TEXT : C_APP, VW - 24 - (tw ? tw + 8 : 0));
		if (tw)
			ui_text(VW - 12 - tw, y + 5, o->time, 1, hi ? C_LIGHT : C_DIM, 0);
		ui_text(12, y + 17, title, 1, C_TEXT, VW - 24);
		ui_text(12, y + 29, body, 1, hi ? C_LIGHT : C_DIM, VW - 24);
	}
	ui_list_bar(&list);
	if (!n)
		draw_empty();
	ui_rect(0, 0, VW, LIST_Y - 2, C_BG);	/* rows scrolled up under the bar */
	ui_rect(0, 0, VW, BAR_H, C_BAR);
	ui_text(8, 12, "Notifications", 1, C_TEXT, 0);
	if (n) {
		int confirm = confirm_until && ui_ms() < confirm_until;
		const char *b = confirm ? "Sûr ?" : "Effacer";

		snprintf(count, sizeof(count), "%d", n);
		ui_text(8 + ui_text_w("Notifications ", 1), 12, count, 1, C_DIM, 0);
		ui_round(CLR_X, 4, CLR_W, 24, 6, btn_down ? UI_PRESS : confirm ? C_OFF : C_BTN);
		ui_text_c(CLR_X + CLR_W / 2, 12, b, 1, C_TEXT);
	}
	draw_link();
	ui_rect(0, LIST_B, VW, VH - LIST_B, C_BG);
	ui_text_c(VW / 2, VH - 18, "Home : retour", 1, C_DIM);
}

static void draw_one(void)
{
	const struct notif *o = &notes[open_one];
	int tw = o->time[0] ? ui_text_w(o->time, 1) : 0, y = BAR_H + 12, lines;

	ui_rect(0, 0, VW, BAR_H, C_BAR);
	ui_text(8, 12, o->app[0] ? o->app : "?", 1, C_APP, VW - 24 - tw);
	if (tw)
		ui_text(VW - 8 - tw, 12, o->time, 1, C_DIM, 0);
	if (o->title[0])
		y += ui_text_wrap(12, y, o->title, 2, C_TEXT, VW - 24, 4) + 8;
	lines = (VH - 40 - y) / 12;
	ui_text_wrap(12, y, o->text, 1, C_LIGHT, VW - 24, lines > 0 ? lines : 1);
	ui_text_c(VW / 2, VH - 30, "Volume + / - : la suivante", 1, C_DIM);
	ui_text_c(VW / 2, VH - 16, "Home ou toucher : la liste", 1, C_DIM);
}

static void draw(void)
{
	ui_rect(0, 0, VW, VH, C_BG);
	if (open_one >= 0)
		draw_one();
	else
		draw_list();
	ui_flush();
}

static void clear_all(void)
{
	if (unlink(NOTIF_FILE) && errno != ENOENT)
		fprintf(stderr, "notifications: %s: %s\n", NOTIF_FILE, strerror(errno));
	confirm_until = 0;
	printf("notifications: cleared\n");
	fflush(stdout);
	load();
}

/* Home and the volume keys; returns 1 to leave the app */
static int key(const struct input_event *e)
{
	int redraw = 0, i;

	if (e->type != EV_KEY || !e->value)
		return 0;
	if (e->code == KEY_HOME) {
		if (e->value != 1)
			return 0;
		if (open_one < 0)
			return 1;
		open_one = -1;
	} else if (open_one >= 0) {
		if (e->code == KEY_VOLUMEUP && open_one > 0)
			open_one--;
		else if (e->code == KEY_VOLUMEDOWN && open_one < n - 1)
			open_one++;
		list.sel = open_one;
		ui_list_show(&list);
	} else if ((i = ui_list_key(&list, e, &redraw)) >= 0) {
		open_one = i;
	}
	draw();
	return 0;
}

static void touch(const struct ui_touch *t)
{
	int redraw = 0, i, on_btn = n && open_one < 0 && t->y < BAR_H && t->x >= CLR_X - 8;

	if (open_one >= 0) {
		if (!t->down && t->was)
			open_one = -1, redraw = 1;
	} else if (t->down && !t->was && on_btn) {
		btn_down = redraw = 1;
	} else if (btn_down) {
		if (!t->down) {
			btn_down = 0;
			redraw = 1;
			if (on_btn && confirm_until && ui_ms() < confirm_until)
				clear_all();
			else if (on_btn)
				confirm_until = ui_ms() + CONFIRM_MS;
		}
	} else if ((i = ui_list_touch(&list, t, &redraw)) >= 0) {
		open_one = i;
	}
	if (redraw)
		draw();
}

int main(void)
{
	struct ui_touch t = { 0 };
	int ts, keys, tty, watch;

	signal(SIGPIPE, SIG_IGN);
	if (ui_open() < 0 || (ts = ui_input("touch")) < 0) {
		fprintf(stderr, "notifications: no screen or touch\n");
		return 1;
	}
	keys = ui_input("buttons");
	tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	/* /tmp: the list, the link's state, the banner coming and going */
	watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (watch >= 0 && inotify_add_watch(watch, NOTIF_DIR, IN_MOVED_TO | IN_CLOSE_WRITE | IN_DELETE) < 0) {
		close(watch);
		watch = -1;
	}
	load();
	printf("notifications: ready (%d)\n", n);
	fflush(stdout);
	draw();
	for (;;) {
		struct pollfd p[3] = { { ts, POLLIN, 0 }, { keys, POLLIN, 0 }, { watch, POLLIN, 0 } };
		struct input_event e;
		char ev[512] __attribute__((aligned(__alignof__(struct inotify_event))));
		ssize_t r;
		int changed = 0;

		/* without inotify, the file is looked at every second */
		if (poll(p, 3, confirm_until || watch < 0 ? 1000 : -1) < 0 && errno != EINTR)
			break;
		if (watch < 0)
			changed = 1;
		while (watch >= 0 && (r = read(watch, ev, sizeof(ev))) > 0)
			for (char *q = ev; q < ev + r;) {
				struct inotify_event *ie = (struct inotify_event *)q;

				if (ie->len && !strncmp(ie->name, "notif", 5))
					changed = 1;
				q += sizeof(*ie) + ie->len;
			}
		if (confirm_until && ui_ms() >= confirm_until) {
			confirm_until = 0;
			changed = 1;
		}
		if (changed) {
			load();
			draw();
		}
		while (keys >= 0 && read(keys, &e, sizeof(e)) == sizeof(e))
			if (key(&e)) {
				printf("notifications: back\n");
				return 0;
			}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e))
				continue;
			touch(&t);
			t.was = t.down;
		}
	}
	return 0;
}
