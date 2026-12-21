// SPDX-License-Identifier: GPL-2.0
/*
 * home: a personal home screen for Linux on the iPod nano, in place of
 * launcher (perso/perso.mk installs it as /bin/launcher, so initramfs/init
 * starts it unchanged). Held upright (Home below the screen): a top bar,
 * then a vertical list, one line an app, that scrolls (as the menus of the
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
 * "Outils" opens a second list, tools[] (the Bluetooth checks and links,
 * used less often); Home or its "Retour" line goes back.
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
	const char *const argv[6];	/* { NULL }: a line that changes list */
};

/* One line each, in this order. The name is drawn 16 pixels a letter (11
 * fit), the hint below it 8 pixels a letter (21 fit). */
static const struct tile tiles[] = {
	{ "Shell", "commandes", '>', 0xff2d6a4fu, { "term", NULL } },
	{ "Réglages", "USB, Bluetooth", 0x0f, 0xff57606au, { "settings", NULL } },
	/* a remote for the music of a phone (AVRCP; bt/btmedia.c), sound on the phone */
	{ "Musique", "du téléphone", 0x0e, 0xff1db954u, { "/apps/musique", NULL } },
	/* the phone's notifications (bt/btnotif.c receives them; android/ sends) */
	{ "Notifs", "messages, alertes", '!', 0xffd2691eu, { "/apps/notifications", NULL } },
	/* buttons that perso/pc/telecommande.py sends, to start things on a computer */
	{ "Télécom.", "boutons du PC", 0x0a, 0xffbf3989u, { "/apps/telecommande", NULL } },
	{ "Outils", "Test BT, Lien PC...", '+', 0xff6e7781u, { NULL } },
};

/* the second list, behind "Outils" */
static const struct tile tools[] = {
	{ "Retour", "à l'accueil", 0x11, 0xff484f58u, { NULL } },
	/* perso/scripts/bt-test: Bluetooth on, a short search, the kernel's lines */
	{ "Test BT", "mise en route", 0x1d, 0xff0969dau,
	  { "term", "sh", "-c", "bt-test; printf '\\nPlay ou Home : retour\\n'; read x", NULL } },
	/* perso/scripts/bt-link: lines of text each way with perso/pc/btlink.py */
	{ "Lien PC", "messages", 0xf0, 0xff1a7f37u,
	  { "term", "sh", "-c", "bt-link; printf '\\nPlay ou Home : retour\\n'; read x", NULL } },
	/* perso/scripts/bt-phone: a Bluetooth serial port for a terminal app on a phone */
	{ "Mobile", "téléphone", 0x12, 0xff8250dfu,
	  { "term", "sh", "-c", "bt-phone; printf '\\nPlay ou Home : retour\\n'; read x", NULL } },
};
#define NT (int)(sizeof(tiles) / sizeof(tiles[0]))
#define NO (int)(sizeof(tools) / sizeof(tools[0]))

#define LIST_Y    24		/* below the top bar */
#define LIST_B    (VH - 36)	/* above the two lines of help; eight lines */

static volatile sig_atomic_t paused, resumed;
static struct ui_list list = { NT, 0, 0, -1, LIST_Y, LIST_B, 0, 0, 0 };
static struct ui_list home_list;	/* the home list, kept while in tools[] */
static const struct tile *cur = tiles;	/* the list shown: tiles or tools */
static unsigned long start_s;

/* to tools[] and back; the home list keeps its place */
static void show_tools(int on)
{
	if (on && cur == tiles) {
		home_list = list;
		list = (struct ui_list){ NO, 1, 0, -1, LIST_Y, LIST_B, 0, 0, 0 };
		cur = tools;
	} else if (!on && cur == tools) {
		list = home_list;
		list.pressed = -1;
		cur = tiles;
	}
	printf("home: %s\n", on ? "tools" : "home list");
	fflush(stdout);
}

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
				snprintf(mem, sizeof(mem), "%ld Mo", strtol(l + 13, NULL, 10) / 1024);	/* free */
		fclose(f);
	}
	ui_rect(0, 0, VW, VH, C_BG);
	for (int i = ui_list_first(&list), y; i < list.n && (y = ui_list_y(&list, i)) < LIST_B; i++) {
		int hi = ui_list_row(&list, i, y);

		ui_round(8, y + 7, 30, 30, 7, cur[i].colour);
		ui_glyph(11, y + 10, cur[i].icon, 3, 0xffffffffu);
		ui_text(48, y + 7, cur[i].name, 2, C_TEXT, VW - 48 - 24);
		ui_text(48, y + 28, cur[i].hint, 1, hi ? 0xffe0e0e0u : C_DIM, VW - 48 - 24);
		if (cur[i].argv[0] || cur == tiles)	/* a small arrow, not on "Retour" */
			ui_glyph(VW - 18, y + 18, 0x10, 1, hi ? C_TEXT : C_DIM);
	}
	ui_list_bar(&list);
	ui_rect(0, 0, VW, LIST_Y, C_BAR);
	ui_text(8, 8, cur == tools ? "Outils" : TITLE, 1, C_TEXT, 0);
	/* right to left: Bluetooth (only where the bundle has it), memory, time */
	x = VW - 8;
	if (stat("/bin/bt", &st) == 0) {
		int on = stat("/tmp/bt/on", &st) == 0;

		x -= ui_text_w("BT", 1);
		ui_text(x, 8, "BT", 1, on ? C_ON : C_DIM, 0);
		x -= 16;
	}
	snprintf(line, sizeof(line), "%lu:%02lu  %s", up / 60, up % 60, mem);
	ui_text(x - ui_text_w(line, 1), 8, line, 1, C_DIM, 0);
	ui_rect(0, LIST_B, VW, VH - LIST_B, C_BG);
	ui_text_c(VW / 2, VH - 30, cur == tools ? "Home : retour à l'accueil" : "Power 1 s : retour ici", 1,
		  C_DIM);
	ui_text_c(VW / 2, VH - 16, "Home 2 s : iPod", 1, C_DIM);
	ui_flush();
}

/* Starts a tile's program and waits for it. Holding Power for 1 second
 * closes it, whatever it is: its process group gets SIGTERM, then SIGKILL
 * 1.5 s later if it is still there (as launcher's run()). */
#define BACK_HOLD_MS 1000
#define BACK_KILL_MS 1500

static void run(const struct tile *tl, int tty, int ts, int bt)
{
	unsigned long power_at = 0, term_at = 0;
	int killed = 0;
	pid_t p;
	int status;

	printf("home: open %s\n", tl->argv[0]);
	fflush(stdout);
	ui_drain(bt);
	p = fork();
	if (p == 0) {
		setpgid(0, 0);
		signal(SIGUSR1, SIG_DFL);
		signal(SIGUSR2, SIG_DFL);
		setenv("TERM_HOME_EXITS", "1", 1);
		execvp(tl->argv[0], (char *const *)tl->argv);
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
				printf("home: Power held, closing %s\n", tl->argv[0]);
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
	printf("home: back from %s\n", tl->argv[0]);
	fflush(stdout);
}

int main(void)
{
	struct ui_touch t = { 0 };
	unsigned long last = 0;
	int ts, bt, tty;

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
	printf("home: ready (%d entries, %d in Outils)\n", NT, NO - 1);
	fflush(stdout);
	draw();
	for (;;) {
		struct pollfd p[2] = { { ts, POLLIN, 0 }, { bt, POLLIN, 0 } };
		struct input_event e;
		int launch = -1, redraw = 0, i, was = list.sel;

		poll(p, bt >= 0 ? 2 : 1, 1000);
		if (resumed) {
			resumed = 0;
			ui_drain(ts);
			ui_drain(bt);
			list.pressed = -1;
			t.was = t.down = 0;
			draw();
			continue;
		}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e) || paused)
				continue;
			if ((i = ui_list_touch(&list, &t, &redraw)) >= 0)
				launch = i;
			t.was = t.down;
		}
		while (bt >= 0 && read(bt, &e, sizeof(e)) == sizeof(e)) {
			if (paused)
				continue;
			if (e.type == EV_KEY && e.code == KEY_HOME && e.value == 1 && cur == tools) {
				show_tools(0);	/* Home: out of Outils */
				redraw = 1;
				continue;
			}
			if ((i = ui_list_key(&list, &e, &redraw)) >= 0)
				launch = i;
		}
		if (list.sel != was) {
			printf("home: select %s\n", cur[list.sel].name);
			fflush(stdout);
		}
		if (paused)
			continue;
		if (launch >= 0 && !cur[launch].argv[0]) {	/* Outils, or Retour */
			show_tools(cur == tiles);
			redraw = 1;
		} else if (launch >= 0) {
			run(&cur[launch], tty, ts, bt);
			t.was = t.down = 0;
			redraw = 1;
		}
		if (redraw || ui_ms() - last >= 1000) {	/* the time and free memory */
			draw();
			last = ui_ms();
		}
	}
}
