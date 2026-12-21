// SPDX-License-Identifier: GPL-2.0
/*
 * home: a personal home screen for Linux on the iPod nano, in place of
 * launcher (perso/perso.mk installs it as /bin/launcher, so initramfs/init
 * starts it unchanged). Held sideways (Home on the right): a top bar, then
 * pages of six tiles, three by two.
 *
 * To add an app: put NAME.c in perso/apps/ (it becomes /apps/NAME;
 * perso/template/bonjour.c is one to copy) and add a line to tiles[]
 * below. `make perso` does the rest. perso/docs/APPS.md is the guide.
 *
 * A tap opens a tile; the home screen comes back when the program ends,
 * and holding Power for 1 second closes any of them (run(), as launcher
 * does). More than six tiles: swipe sideways, or Volume + and -, for the
 * other pages.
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

/* The names are drawn 16 pixels a letter: up to 8 letters fit a tile. */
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
	/* a remote for the music of a phone (AVRCP; bt/btmedia.c), sound on the phone */
	{ "Musique", "du téléphone", 0x0e, 0xff1db954u, { "/apps/musique", NULL } },
	/* buttons that perso/pc/telecommande.py sends, to start things on a computer */
	{ "Télécom.", "boutons du PC", 0x0a, 0xffbf3989u, { "/apps/telecommande", NULL } },
};
#define NT (int)(sizeof(tiles) / sizeof(tiles[0]))

#define COLS      3
#define ROWS      2
#define PER_PAGE  (COLS * ROWS)
#define NPAGES    ((NT + PER_PAGE - 1) / PER_PAGE)
#define TW        134
#define TH        92
#define ICON_S    5		/* the icon: one character, 40 x 40 */

/* a finger that moves this far sideways is turning the page, not tapping */
#define SWIPE_START 24
#define SWIPE_PX    48

static volatile sig_atomic_t paused, resumed;
static int pressed = -1, page;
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

/* where slot 0..5 of the page is */
static void slot_box(int slot, int *x, int *y)
{
	*x = 8 + (slot % COLS) * (TW + 7);
	*y = 28 + (slot / COLS) * (TH + 4);
}

/* the tile under a point of the page shown, or -1 */
static int tile_at(int px, int py)
{
	for (int slot = 0; slot < PER_PAGE; slot++) {
		int i = page * PER_PAGE + slot, x, y;

		if (i >= NT)
			break;
		slot_box(slot, &x, &y);
		if (px >= x && px < x + TW && py >= y && py < y + TH)
			return i;
	}
	return -1;
}

static void turn(int by)
{
	int to = page + by;

	if (to < 0 || to >= NPAGES || to == page)
		return;
	page = to;
	printf("home: page %d\n", page + 1);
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
	ui_rect(0, 0, VW, 24, C_BAR);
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

	for (int slot = 0; slot < PER_PAGE; slot++) {
		int i = page * PER_PAGE + slot, y;
		uint32_t c;

		if (i >= NT)
			break;
		c = tiles[i].colour;
		slot_box(slot, &x, &y);
		if (i == pressed)
			c = (c & 0xff000000u) | ((c >> 1) & 0x7f7f7fu);
		ui_round(x, y, TW, TH, 10, c);
		ui_glyph(x + TW / 2 - 4 * ICON_S, y + 8, tiles[i].icon, ICON_S, 0xffffffffu);
		ui_text_c(x + TW / 2, y + 54, tiles[i].name, 2, 0xffffffffu);
		ui_text_c(x + TW / 2, y + 76, tiles[i].hint, 1, 0xffe0e0e0u);
	}
	/* one dot a page, the one shown in white */
	for (int p = 0; NPAGES > 1 && p < NPAGES; p++)
		ui_round(VW / 2 - NPAGES * 6 + p * 12 + 3, 220, 6, 6, 3, p == page ? C_TEXT : 0xff30363du);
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
	int ts, bt, tty, down_x = 0, swiping = 0;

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
	printf("home: ready (%d tiles, %d pages)\n", NT, NPAGES);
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
				down_x = t.x;
				swiping = 0;
				pressed = tile_at(t.x, t.y);
				redraw = 1;
			} else if (t.down && !swiping && abs(t.x - down_x) > SWIPE_START) {
				swiping = 1;
				pressed = -1;
				redraw = 1;
			} else if (!t.down && t.was) {
				if (swiping)
					turn(t.x - down_x <= -SWIPE_PX ? 1 : t.x - down_x >= SWIPE_PX ? -1 : 0);
				else if (pressed >= 0 && tile_at(t.x, t.y) == pressed)
					launch = pressed;
				pressed = -1;
				redraw = 1;
			}
			t.was = t.down;
		}
		while (bt >= 0 && read(bt, &e, sizeof(e)) == sizeof(e)) {
			if (paused || e.type != EV_KEY || e.value != 1)
				continue;
			if (e.code == KEY_VOLUMEUP || e.code == KEY_VOLUMEDOWN) {
				turn(e.code == KEY_VOLUMEUP ? 1 : -1);
				redraw = 1;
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
