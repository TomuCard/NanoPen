// SPDX-License-Identifier: GPL-2.0
/*
 * home: a personal home screen for Linux on the iPod nano, in place of
 * launcher (perso/perso.mk installs it as /bin/launcher, so initramfs/init
 * starts it unchanged). Held sideways (Home on the right): a top bar, then
 * a vertical list, one line an app, that scrolls (as the menus of the
 * classic iPods).
 *
 * To add an app: put NAME.c in perso/apps/ (it becomes /apps/NAME;
 * perso/template/bonjour.c is one to copy) and add a line to tiles[]
 * below. `make perso` does the rest. perso/docs/APPS.md is the guide.
 *
 * A tap on a line opens it; the home screen comes back when the program
 * ends, and holding Power for 1 second closes any of them (run(), as
 * launcher does). Dragging the finger up or down scrolls the list.
 * Buttons: Volume + and - move the highlight up and down (held, it
 * repeats), Play/pause opens the highlighted line.
 * Like launcher and term, it stops drawing on SIGUSR1 and draws again on
 * SIGUSR2 (/tmp/term.pid), so a program started from the serial shell can
 * use the screen.
 */
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "ui.h"

#define TITLE    "Mon iPod"

#define C_BG     0xff0d1117u
#define C_BAR    0xff161b22u
#define C_TEXT   0xffe6edf3u
#define C_DIM    0xff8b949eu
#define C_ON     0xff2ea043u

struct tile {
	const char *name, *hint;
	unsigned char icon;	/* a character of the 8x8 font (code page 437) */
	uint32_t colour;
	const char *const argv[6];
};

/* One line each, in this order. The name is drawn 16 pixels a letter, the
 * hint 8: about 12 and 16 letters fit side by side. */
static const struct tile tiles[] = {
	{ "Shell", "commandes", '>', 0xff2d6a4fu, { "term", NULL } },
	{ "Réglages", "USB, Bluetooth", 0x0f, 0xff57606au, { "settings", NULL } },
	/* perso/scripts/bt-test: Bluetooth on, a short search, the kernel's lines */
	{ "Test BT", "mise en route", 0x1d, 0xff0969dau,
	  { "term", "sh", "-c", "bt-test; printf '\\nPlay ou Home : retour\\n'; read x", NULL } },
	/* perso/scripts/bt-link: lines of text each way with perso/pc/btlink.py */
	{ "Lien PC", "messages", 0xf0, 0xff1a7f37u,
	  { "term", "sh", "-c", "bt-link; printf '\\nPlay ou Home : retour\\n'; read x", NULL } },
	/* perso/scripts/bt-phone: a Bluetooth serial port for a terminal app on a phone */
	{ "Mobile", "téléphone", 0x12, 0xff8250dfu,
	  { "term", "sh", "-c", "bt-phone; printf '\\nPlay ou Home : retour\\n'; read x", NULL } },
	/* buttons that perso/pc/telecommande.py sends, to start things on a computer */
	{ "Télécom.", "boutons du PC", 0x0a, 0xffbf3989u, { "/apps/telecommande", NULL } },
};
#define NT (int)(sizeof(tiles) / sizeof(tiles[0]))

#define LIST_Y    24		/* below the top bar */
#define LIST_B    224		/* above the line of help */
#define ROW_H     40		/* five lines shown */
#define LIST_H    (LIST_B - LIST_Y)
#define MAX_SCROLL (NT * ROW_H > LIST_H ? NT * ROW_H - LIST_H : 0)
#define C_SEL     0xff1f6febu	/* the highlighted line */

/* a finger that moves this far up or down is scrolling, not tapping */
#define DRAG_START 10

static volatile sig_atomic_t paused, resumed;
static int pressed = -1, sel, scroll;
static unsigned long start_s;

static void on_sig(int s)
{
	if (s == SIGUSR1)
		paused = 1;
	else {
		paused = 0;
		resumed = 1;
	}
}

static void own_screen(void)
{
	FILE *f = fopen("/tmp/term.pid", "w");

	if (f) {
		fprintf(f, "%d\n", getpid());
		fclose(f);
	}
}

/* the line under a point of the screen, or -1 */
static int row_at(int px, int py)
{
	int i;

	(void)px;
	if (py < LIST_Y || py >= LIST_B)
		return -1;
	i = (py - LIST_Y + scroll) / ROW_H;
	return i < NT ? i : -1;
}

static void set_scroll(int s)
{
	scroll = s < 0 ? 0 : s > MAX_SCROLL ? MAX_SCROLL : s;
}

/* moves the highlight by one line and scrolls to keep it in view */
static void move_sel(int by)
{
	int to = sel + by;

	if (to < 0 || to >= NT)
		return;
	sel = to;
	if (sel * ROW_H < scroll)
		set_scroll(sel * ROW_H);
	else if ((sel + 1) * ROW_H > scroll + LIST_H)
		set_scroll((sel + 1) * ROW_H - LIST_H);
	printf("home: select %s\n", tiles[sel].name);
	fflush(stdout);
}

static void draw(void)
{
	char line[96], mem[24] = "?";
	FILE *f = fopen("/proc/meminfo", "r");
	unsigned long up = time(NULL) - start_s;
	struct stat st;
	int x;

	if (f) {
		char l[80];

		while (fgets(l, sizeof(l), f))
			if (!strncmp(l, "MemAvailable:", 13))
				snprintf(mem, sizeof(mem), "%ld Mo", strtol(l + 13, NULL, 10) / 1024);
		fclose(f);
	}
	ui_rect(0, 0, VW, VH, C_BG);
	for (int i = scroll / ROW_H; i < NT && i * ROW_H - scroll < LIST_H; i++) {
		int y = LIST_Y + i * ROW_H - scroll, hw = ui_text_w(tiles[i].hint, 1);
		uint32_t bg = i == pressed ? 0xff0b3d91u : i == sel ? C_SEL : 0;

		if (bg)
			ui_rect(0, y, VW, ROW_H, bg);
		else
			ui_rect(48, y + ROW_H - 1, VW - 48, 1, 0xff21262du);
		ui_round(8, y + 5, 30, 30, 7, tiles[i].colour);
		ui_glyph(11, y + 8, tiles[i].icon, 3, 0xffffffffu);
		ui_text(48, y + 12, tiles[i].name, 2, C_TEXT, VW - 48 - 34 - hw - 12);
		ui_text(VW - 34 - hw, y + 16, tiles[i].hint, 1, bg ? 0xffe0e0e0u : C_DIM, 0);
		ui_glyph(VW - 22, y + 16, 0x10, 1, bg ? C_TEXT : C_DIM);	/* a small arrow */
	}
	/* a thin bar on the right when the list is longer than the screen */
	if (MAX_SCROLL) {
		int h = LIST_H * LIST_H / (NT * ROW_H);

		ui_rect(VW - 4, LIST_Y + (LIST_H - h) * scroll / MAX_SCROLL, 3, h, 0xff484f58u);
	}
	ui_rect(0, 0, VW, LIST_Y, C_BAR);
	ui_text(8, 8, TITLE, 1, C_TEXT, 0);
	/* right to left: Bluetooth (only where the bundle has it), memory, time */
	x = VW - 8;
	if (stat("/bin/bt", &st) == 0) {
		int on = stat("/tmp/bt/on", &st) == 0;

		x -= ui_text_w("BT", 1);
		ui_text(x, 8, "BT", 1, on ? C_ON : C_DIM, 0);
		x -= 16;
	}
	snprintf(line, sizeof(line), "%lu:%02lu  %s libres", up / 60, up % 60, mem);
	ui_text(x - ui_text_w(line, 1), 8, line, 1, C_DIM, 0);
	ui_rect(0, LIST_B, VW, VH - LIST_B, C_BG);
	ui_text_c(VW / 2, 230, "Power 1 s : retour ici.  Home 2 s : iPod", 1, C_DIM);
	ui_flush();
}

/* Starts a tile's program and waits for it. Holding Power for 1 second
 * closes it, whatever it is: its process group gets SIGTERM, then SIGKILL
 * 1.5 s later if it is still there (as launcher's run()). */
#define BACK_HOLD_MS 1000
#define BACK_KILL_MS 1500

static void run(int i, int tty, int ts, int bt)
{
	unsigned long power_at = 0, term_at = 0;
	int killed = 0;
	pid_t p;
	int status;

	printf("home: open %s\n", tiles[i].argv[0]);
	fflush(stdout);
	ui_drain(bt);
	p = fork();
	if (p == 0) {
		setpgid(0, 0);
		signal(SIGUSR1, SIG_DFL);
		signal(SIGUSR2, SIG_DFL);
		setenv("TERM_HOME_EXITS", "1", 1);
		execvp(tiles[i].argv[0], (char *const *)tiles[i].argv);
		_exit(127);
	}
	if (p > 0) {
		setpgid(p, p);
		for (;;) {
			struct pollfd pf = { bt, POLLIN, 0 };
			struct input_event e;
			pid_t r = waitpid(p, &status, WNOHANG);

			if (r == p || (r < 0 && errno != EINTR))
				break;
			poll(&pf, bt >= 0 ? 1 : 0, 50);
			while (bt >= 0 && read(bt, &e, sizeof(e)) == sizeof(e)) {
				if (e.type != EV_KEY || e.code != KEY_POWER || e.value == 2)
					continue;
				power_at = e.value ? (ui_ms() ? ui_ms() : 1) : 0;
			}
			if (power_at && !term_at && ui_ms() - power_at >= BACK_HOLD_MS) {
				printf("home: Power held, closing %s\n", tiles[i].argv[0]);
				fflush(stdout);
				kill(-p, SIGTERM);
				kill(p, SIGTERM);
				term_at = ui_ms() ? ui_ms() : 1;
			}
			if (term_at && !killed && ui_ms() - term_at >= BACK_KILL_MS) {
				kill(-p, SIGKILL);
				kill(p, SIGKILL);
				killed = 1;
			}
		}
	}
	/* back: take the screen again */
	own_screen();
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	usleep(150000);
	ui_drain(ts);
	ui_drain(bt);
	paused = 0;
	printf("home: back from %s\n", tiles[i].argv[0]);
	fflush(stdout);
}

int main(void)
{
	struct ui_touch t = { 0 };
	unsigned long last = 0;
	int ts, bt, tty, down_y = 0, scroll0 = 0, dragging = 0;

	if (ui_open() < 0) {
		fprintf(stderr, "home: no 240x432 framebuffer\n");
		return 1;
	}
	ts = ui_input("touch");
	bt = ui_input("buttons");
	if (ts < 0) {
		fprintf(stderr, "home: no touch screen\n");
		return 1;
	}
	tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	signal(SIGUSR1, on_sig);
	signal(SIGUSR2, on_sig);
	signal(SIGCHLD, SIG_DFL);
	start_s = time(NULL);
	own_screen();
	printf("home: ready (%d entries)\n", NT);
	fflush(stdout);
	draw();
	for (;;) {
		struct pollfd p[2] = { { ts, POLLIN, 0 }, { bt, POLLIN, 0 } };
		struct input_event e;
		int launch = -1, redraw = 0;

		poll(p, bt >= 0 ? 2 : 1, 1000);
		if (resumed) {
			resumed = 0;
			ui_drain(ts);
			ui_drain(bt);
			pressed = -1;
			t.was = t.down = 0;
			draw();
			continue;
		}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e) || paused)
				continue;
			if (t.down && !t.was) {
				down_y = t.y;
				scroll0 = scroll;
				dragging = 0;
				pressed = row_at(t.x, t.y);
				redraw = 1;
			} else if (t.down && !dragging && abs(t.y - down_y) > DRAG_START) {
				dragging = 1;
				pressed = -1;
			}
			if (t.down && dragging && scroll != scroll0 - (t.y - down_y)) {
				set_scroll(scroll0 - (t.y - down_y));
				redraw = 1;
			}
			if (!t.down && t.was) {
				if (!dragging && pressed >= 0 && row_at(t.x, t.y) == pressed)
					launch = sel = pressed;
				pressed = -1;
				redraw = 1;
			}
			t.was = t.down;
		}
		while (bt >= 0 && read(bt, &e, sizeof(e)) == sizeof(e)) {
			if (paused || e.type != EV_KEY || !e.value)
				continue;
			if (e.code == KEY_VOLUMEUP || e.code == KEY_VOLUMEDOWN) {
				move_sel(e.code == KEY_VOLUMEUP ? -1 : 1);
				redraw = 1;
			} else if (e.code == KEY_PLAYPAUSE && e.value == 1) {
				launch = sel;
			}
		}
		if (paused)
			continue;
		if (launch >= 0) {
			run(launch, tty, ts, bt);
			t.was = t.down = 0;
			redraw = 1;
		}
		if (redraw || ui_ms() - last >= 1000) {	/* the time and free memory */
			draw();
			last = ui_ms();
		}
	}
}
