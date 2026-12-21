// SPDX-License-Identifier: GPL-2.0
/*
 * hello: the app to copy to start a new one for the home screen
 * (perso/home.c): cp it to perso/apps/NAME.c. Here it is built by `make`,
 * so that it is known to compile, and left out of linux.bin.
 * It draws with initramfs/ui.h (the view is 240 x 432, held upright, Home
 * below the screen), counts the taps on a button and names the last key
 * pressed. Its text is in the files of lang/ (L_HELLO_...): a new app adds
 * its own keys there, in lang/en.txt at least (a language without them
 * shows the English text).
 * Home goes back to the home screen. Holding Home for 1 second does too,
 * in every app: the home screen closes the app itself.
 */
#include <poll.h>

#include "ui.h"

#define C_BG     0xff0d1117u
#define C_BAR    0xff161b22u
#define C_TEXT   0xffe6edf3u
#define C_DIM    0xff8b949eu
#define C_BTN    0xff8250dfu

/* the button */
#define BX 20
#define BY 150
#define BW 200
#define BH 56

static int taps;
static const char *key = L_HELLO_NONE;

static int in_button(int x, int y)
{
	return x >= BX && x < BX + BW && y >= BY && y < BY + BH;
}

static void draw(int pressed)
{
	char line[64];

	ui_rect(0, 0, VW, VH, C_BG);
	ui_rect(0, 0, VW, 24, C_BAR);
	ui_text(8, 8, L_HELLO_TITLE, 1, C_TEXT, 0);
	ui_text(VW - 8 - ui_text_w(L_BACK_HINT, 1), 8, L_BACK_HINT, 1, C_DIM, 0);

	ui_text_c(VW / 2, 70, L_HELLO_BIG, 3, C_TEXT);
	ui_round(BX, BY, BW, BH, 12, pressed ? 0xff5b3aa0u : C_BTN);
	ui_text_c(VW / 2, BY + 20, L_HELLO_TOUCH, 2, 0xffffffffu);
	snprintf(line, sizeof(line), taps == 1 ? L_HELLO_TAP : L_HELLO_TAPS, taps);
	ui_text_c(VW / 2, 240, line, 2, C_TEXT);
	snprintf(line, sizeof(line), L_HELLO_LAST, key);
	ui_text_c(VW / 2, 276, line, 1, C_DIM);
	ui_flush();
}

int main(void)
{
	struct ui_touch t = { 0 };
	int ts, bt, tty, pressed = 0;

	if (ui_open() < 0 || (ts = ui_input("touch")) < 0) {
		fprintf(stderr, "hello: no screen or touch\n");
		return 1;
	}
	bt = ui_input("buttons");
	tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	printf("hello: ready\n");
	fflush(stdout);
	draw(0);
	for (;;) {
		struct pollfd p[2] = { { ts, POLLIN, 0 }, { bt, POLLIN, 0 } };
		struct input_event e;

		poll(p, bt >= 0 ? 2 : 1, -1);
		while (bt >= 0 && read(bt, &e, sizeof(e)) == sizeof(e)) {
			if (e.type != EV_KEY || e.value != 1)
				continue;
			if (e.code == KEY_HOME) {
				printf("hello: back\n");
				return 0;
			}
			key = e.code == KEY_PLAYPAUSE ? "Play" : e.code == KEY_VOLUMEUP ? "Volume +" :
			      e.code == KEY_VOLUMEDOWN ? "Volume -" : e.code == KEY_POWER ? "Power" : "?";
		}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e))
				continue;
			if (t.down && !t.was)
				pressed = in_button(t.x, t.y);
			else if (!t.down && t.was) {
				if (pressed && in_button(t.x, t.y)) {
					taps++;
					printf("hello: %d\n", taps);
					fflush(stdout);
				}
				pressed = 0;
			}
			t.was = t.down;
		}
		draw(pressed);
	}
}
