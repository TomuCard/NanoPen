// SPDX-License-Identifier: GPL-2.0
/*
 * home: a personal home screen for Linux on the iPod nano, in place of
 * launcher (perso/perso.mk installs it as /bin/launcher, so initramfs/init
 * starts it unchanged). Held upright (Home below the screen): a top bar,
 * then a vertical list, one line an app, that scrolls (as the menus of the
 * classic iPods).
 *
 * To add an app: put NAME.c in perso/apps/ (it becomes /apps/NAME;
 * perso/template/hello.c is one to copy) and add a line to tiles[]
 * below; its text goes in the files of lang/. `make` does the rest.
 * docs/APPS.md is the guide.
 *
 * A tap on a line opens it; the home screen comes back when the program
 * ends, and holding Home for 1 second closes any of them (run(), as
 * launcher does with Power). Power is the kernel's: a short press turns the
 * screen off (mach-nano7/sleep.c), held 2 seconds it goes back to the iPod
 * software (mach-nano7/buttons.c). Dragging the finger up
 * or down scrolls the list. Buttons: Volume + and - move the highlight up
 * and down (held, it repeats), Play/pause opens the highlighted line.
 * "Tools" opens a second list, tools[] (the Shell, the Bluetooth checks
 * and links, used less often); Home or its "Back" line goes back.
 * The text is in lang/NANOPEN_LANG.txt (L_HOME_...).
 * The top bar: the time (the iPod's clock, which the kernel reads at
 * start), the free memory, and BT: grey off, white on, green when a device
 * is connected.
 * Like launcher and term, it stops drawing on SIGUSR1 and draws again on
 * SIGUSR2 (/tmp/term.pid), so a program started from the serial shell can
 * use the screen.
 */
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "ui.h"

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

/* One line each, in this order. The name is drawn 16 pixels a letter (10
 * fit beside the icon), the hint below it 8 pixels a letter (21 fit). */
static const struct tile tiles[] = {
	{ L_HOME_SETTINGS, L_HOME_SETTINGS_HINT, 0x0f, 0xff57606au, { "settings", NULL } },
	/* a remote for the music of a phone (AVRCP; bt/btmedia.c), sound on the phone */
	{ L_HOME_MUSIC, L_HOME_MUSIC_HINT, 0x0e, 0xff1db954u, { "/apps/music", NULL } },
	/* the phone's notifications (bt/btnotif.c receives them; android/ sends) */
	{ L_HOME_NOTIFS, L_HOME_NOTIFS_HINT, '!', 0xffd2691eu, { "/apps/notifications", NULL } },
	/* buttons that perso/pc/remote.py sends, to start things on a computer */
	{ L_HOME_REMOTE, L_HOME_REMOTE_HINT, 0x0a, 0xffbf3989u, { "/apps/remote", NULL } },
	{ L_HOME_TOOLS, L_HOME_TOOLS_HINT, '+', 0xff6e7781u, { NULL } },
};

/* a terminal tile's script, then "Play or Home: back" (/etc/nanopen-lang)
 * until a key: what it said stays on the screen */
#define TERM_TILE(script) \
	{ "term", "sh", "-c", ". /etc/nanopen-lang; " script "; printf '\\n%s\\n' \"$L_SH_TILE_END\"; read x", NULL }

/* the second list, behind "Tools" */
static const struct tile tools[] = {
	{ L_HOME_BACK, L_HOME_BACK_HINT, 0x11, 0xff484f58u, { NULL } },
	{ L_HOME_SHELL, L_HOME_SHELL_HINT, '>', 0xff2d6a4fu, { "term", NULL } },
	/* perso/scripts/bt-test: Bluetooth on, a short search, the kernel's lines */
	{ L_HOME_BTTEST, L_HOME_BTTEST_HINT, 0x1d, 0xff0969dau, TERM_TILE("bt-test") },
	/* perso/scripts/bt-link: lines of text each way with perso/pc/btlink.py */
	{ L_HOME_PCLINK, L_HOME_PCLINK_HINT, 0xf0, 0xff1a7f37u, TERM_TILE("bt-link") },
	/* perso/scripts/bt-phone: a Bluetooth serial port for a terminal app on a phone */
	{ L_HOME_MOBILE, L_HOME_MOBILE_HINT, 0x12, 0xff8250dfu, TERM_TILE("bt-phone") },
};
#define NT (int)(sizeof(tiles) / sizeof(tiles[0]))
#define NO (int)(sizeof(tools) / sizeof(tools[0]))

#define LIST_Y    24		/* below the top bar */
#define LIST_B    VH		/* down to the bottom: nine lines */

static volatile sig_atomic_t paused, resumed;
static struct ui_list list = { NT, 0, 0, -1, LIST_Y, LIST_B, 0, 0, 0 };
static struct ui_list home_list;	/* the home list, kept while in tools[] */
static const struct tile *cur = tiles;	/* the list shown: tiles or tools */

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

/* a Bluetooth device is connected: the kernel shows each link as
 * /sys/class/bluetooth/hci0:HANDLE */
static int bt_linked(void)
{
	DIR *d = opendir("/sys/class/bluetooth");
	struct dirent *e;
	int n = 0;

	while (d && !n && (e = readdir(d)))
		n = strchr(e->d_name, ':') != NULL;
	if (d)
		closedir(d);
	return n;
}

static void draw(void)
{
	char clock[8] = "--:--", mem[24] = "?";
	FILE *f = fopen("/proc/meminfo", "r");
	time_t now = time(NULL);
	struct stat st;
	struct tm tm;
	int x;

	if (f) {
		char l[80];

		while (fgets(l, sizeof(l), f))
			if (!strncmp(l, "MemAvailable:", 13))
				snprintf(mem, sizeof(mem), L_HOME_MEM, strtol(l + 13, NULL, 10) / 1024);	/* free */
		fclose(f);
	}
	ui_rect(0, 0, VW, VH, C_BG);
	for (int i = ui_list_first(&list), y; i < list.n && (y = ui_list_y(&list, i)) < LIST_B; i++) {
		int hi = ui_list_row(&list, i, y);

		ui_round(8, y + 7, 30, 30, 7, cur[i].colour);
		ui_glyph(11, y + 10, cur[i].icon, 3, 0xffffffffu);
		ui_text(48, y + 7, cur[i].name, 2, C_TEXT, VW - 48 - 24);
		ui_text(48, y + 28, cur[i].hint, 1, hi ? 0xffe0e0e0u : C_DIM, VW - 48 - 24);
		if (cur[i].argv[0] || cur == tiles)	/* a small arrow, not on "Back" */
			ui_glyph(VW - 18, y + 18, 0x10, 1, hi ? C_TEXT : C_DIM);
	}
	ui_list_bar(&list);
	ui_rect(0, 0, VW, LIST_Y, C_BAR);
	/* the time: the iPod's own clock (the kernel sets Linux's from it) */
	if (localtime_r(&now, &tm) && tm.tm_year > 100)
		strftime(clock, sizeof(clock), "%H:%M", &tm);
	ui_text(8, 8, clock, 1, C_TEXT, 0);
	if (cur == tools)
		ui_text_c(VW / 2, 8, L_HOME_TOOLS, 1, C_TEXT);
	/* right to left: Bluetooth (only where the bundle has it), free memory */
	x = VW - 8;
	if (stat("/bin/bt", &st) == 0) {
		int on = stat("/tmp/bt/on", &st) == 0;

		x -= ui_text_w("BT", 1);
		ui_text(x, 8, "BT", 1, !on ? C_DIM : bt_linked() ? C_ON : C_TEXT, 0);
		x -= 16;
	}
	ui_text(x - ui_text_w(mem, 1), 8, mem, 1, C_DIM, 0);
	ui_flush();
}

/* Starts a tile's program and waits for it. Holding Home for 1 second
 * closes it, whatever it is: its process group gets SIGTERM, then SIGKILL
 * 1.5 s later if it is still there (as launcher's run(), there with
 * Power). Most apps already go back on a short Home press. */
#define BACK_HOLD_MS 1000
#define BACK_KILL_MS 1500

static void run(const struct tile *tl, int tty, int ts, int bt)
{
	unsigned long home_at = 0, term_at = 0;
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
				if (e.type != EV_KEY || e.code != KEY_HOME || e.value == 2)
					continue;
				home_at = e.value ? (ui_ms() ? ui_ms() : 1) : 0;
			}
			if (home_at && !term_at && ui_ms() - home_at >= BACK_HOLD_MS) {
				printf("home: Home held, closing %s\n", tl->argv[0]);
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
	own_screen();
	printf("home: ready (%d entries, %d in Tools)\n", NT, NO - 1);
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
				show_tools(0);	/* Home: out of Tools */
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
		if (launch >= 0 && !cur[launch].argv[0]) {	/* Tools, or Back */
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
