// SPDX-License-Identifier: GPL-2.0
/*
 * telecommande: buttons on the iPod that start things on a computer, over
 * Bluetooth. The computer's side is perso/pc/telecommande.py: it holds the
 * list of buttons and what each one runs. The iPod only shows what it is
 * sent, so a new button needs no new linux.bin.
 *
 * The iPod waits (perso/l2cap.h, PSM 0x1003) and the computer opens the
 * channel. One message is one line of text:
 *   computer -> iPod   "buttons"       forget the buttons shown
 *                      "button NAME"   one more button, in this order
 *                      "status TEXT"   a line for the bottom of the screen
 *   iPod -> computer   "press NAME"    that button was touched
 * NAME and TEXT are UTF-8; initramfs/ui.h draws a few accented letters and
 * the others as '?'.
 *
 * Bluetooth is turned on ("bt on") if it is off. Six buttons a page; a
 * swipe to the left or right, or Volume + and -, turns the pages as on the
 * home screen. Home goes back to the home screen, which closes the channel.
 *
 * For tests: lines written to the FIFO /tmp/telecommande.test, if it is
 * there when the app starts, are taken as messages from the computer.
 */
#include <poll.h>
#include <stdlib.h>

#include "ui.h"
#include "l2cap.h"

#define PSM       0x1003
#define TEST_FIFO "/tmp/telecommande.test"

#define C_BG     0xff0d1117u
#define C_BAR    0xff161b22u
#define C_TEXT   0xffe6edf3u
#define C_DIM    0xff8b949eu

#define MAX_BTN  24
#define NAME_LEN 48
#define PER_PAGE 6
/* two columns of three buttons */
#define BW 204
#define BH 56
#define BX(i) (8 + ((i) % 2) * (BW + 8))
#define BY(i) (30 + ((i) / 2) * (BH + 6))
/* a finger that moves this far sideways is turning the page, not tapping */
#define SWIPE_START 24
#define SWIPE_PX    48

enum { STARTING, NO_BT, WAITING, LINKED };

static char btn[MAX_BTN][NAME_LEN], status[80], own[18] = "ADRESSE";
static int nbtn, page, state = STARTING, pressed = -1;

static uint32_t colour(int i)
{
	static const uint32_t c[] = { 0xffd9480fu, 0xff1f6febu, 0xff2d6a4fu,
				      0xff8250dfu, 0xff0f7b6cu, 0xff9a6700u };

	return c[i % 6];
}

/* one or two lines, as large as fits */
static void label(int x, int y, const char *s)
{
	char a[NAME_LEN], *sp = NULL, *p;
	int max = BW - 12, half = (int)strlen(s) / 2;

	if (ui_text_w(s, 2) <= max) {
		ui_text_c(x + BW / 2, y + 20, s, 2, 0xffffffffu);
		return;
	}
	snprintf(a, sizeof(a), "%.*s", NAME_LEN - 1, s);
	for (p = a; (p = strchr(p, ' ')); p++)
		if (!sp || abs((int)(p - a) - half) < abs((int)(sp - a) - half))
			sp = p;
	if (!sp) {
		ui_text(x + 6, y + 24, a, 1, 0xffffffffu, max);
		return;
	}
	*sp++ = 0;
	for (int l = 0; l < 2; l++) {
		const char *t = l ? sp : a;
		int sc = ui_text_w(a, 2) <= max && ui_text_w(sp, 2) <= max ? 2 : 1;
		int w = ui_text_w(t, sc), ly = y + (sc == 2 ? 9 + l * 22 : 17 + l * 14);

		if (w <= max)
			ui_text_c(x + BW / 2, ly, t, sc, 0xffffffffu);
		else
			ui_text(x + 6, ly, t, sc, 0xffffffffu, max);
	}
}

static void draw(void)
{
	int pages = (nbtn + PER_PAGE - 1) / PER_PAGE;
	char line[64];

	ui_rect(0, 0, VW, VH, C_BG);
	ui_rect(0, 0, VW, 24, C_BAR);
	ui_text(8, 8, "Télécommande", 1, C_TEXT, 0);
	ui_text(VW - 8 - ui_text_w("Home : retour", 1), 8, "Home : retour", 1, C_DIM, 0);
	if (!nbtn) {
		ui_text_c(VW / 2, 56, state == STARTING ? "Bluetooth..." : state == NO_BT ? "Pas de Bluetooth" :
			  state == WAITING ? "En attente du PC" : "PC connecté", 2, C_TEXT);
		if (state == STARTING)
			ui_text_c(VW / 2, 100, "Mise en route, 1 minute au plus.", 1, C_DIM);
		if (state == NO_BT)
			ui_text_c(VW / 2, 100, "Voir la tuile Test BT.", 1, C_DIM);
		if (state == WAITING) {
			ui_text_c(VW / 2, 100, "Sur le PC, dans le dossier du projet :", 1, C_DIM);
			snprintf(line, sizeof(line), "python3 perso/pc/telecommande.py %s", own);
			ui_text_c(VW / 2, 118, line, 1, C_TEXT);
			ui_text_c(VW / 2, 150, "Les boutons viennent du PC.", 1, C_DIM);
		}
		if (state == LINKED)
			ui_text_c(VW / 2, 100, "Aucun bouton reçu.", 1, C_DIM);
	}
	for (int i = page * PER_PAGE; i < nbtn && i < (page + 1) * PER_PAGE; i++) {
		int k = i - page * PER_PAGE;
		uint32_t c = colour(i);

		if (i == pressed)
			c = 0xff000000u | ((c >> 1) & 0x7f7f7fu);
		ui_round(BX(k), BY(k), BW, BH, 10, c);
		label(BX(k), BY(k), btn[i]);
	}
	ui_text(8, 226, status, 1, C_DIM, pages > 1 ? VW - 64 : VW - 16);
	if (pages > 1) {
		snprintf(line, sizeof(line), "%d/%d", page + 1, pages);
		ui_text(VW - 8 - ui_text_w(line, 1), 226, line, 1, C_DIM, 0);
	}
	ui_flush();
}

static int hit(int x, int y)
{
	for (int i = page * PER_PAGE; i < nbtn && i < (page + 1) * PER_PAGE; i++) {
		int k = i - page * PER_PAGE;

		if (x >= BX(k) && x < BX(k) + BW && y >= BY(k) && y < BY(k) + BH)
			return i;
	}
	return -1;
}

static void turn(int d)
{
	int pages = (nbtn + PER_PAGE - 1) / PER_PAGE;

	if (page + d < 0 || page + d >= pages)
		return;
	page += d;
	printf("telecommande: page %d\n", page + 1);
	fflush(stdout);
}

/* one message from the computer */
static void message(const char *m)
{
	if (!strcmp(m, "buttons")) {
		nbtn = page = 0;
		pressed = -1;
	} else if (!strncmp(m, "button ", 7) && m[7] && nbtn < MAX_BTN) {
		snprintf(btn[nbtn++], NAME_LEN, "%s", m + 7);
		printf("telecommande: buttons %d\n", nbtn);
	} else if (!strncmp(m, "status ", 7)) {
		snprintf(status, sizeof(status), "%s", m + 7);
	}
	fflush(stdout);
}

static void press(int ch, int i)
{
	char m[NAME_LEN + 8];
	int n = snprintf(m, sizeof(m), "press %s", btn[i]);

	if (ch >= 0 && send(ch, m, n, MSG_NOSIGNAL | MSG_DONTWAIT) == n) {
		snprintf(status, sizeof(status), "%s : envoyé", btn[i]);
		printf("telecommande: press %s\n", btn[i]);
	} else {
		snprintf(status, sizeof(status), "%s : pas de PC, rien envoyé", btn[i]);
		printf("telecommande: press %s (not sent)\n", btn[i]);
	}
	fflush(stdout);
}

static int bluetooth_on(void)
{
	char line[64] = "";
	FILE *f = popen("bt status 2>/dev/null", "r");

	if (f) {
		if (!fgets(line, sizeof(line), f))
			line[0] = 0;
		pclose(f);
	}
	return !strncmp(line, "bt: on", 6) || system("bt on >/dev/null 2>&1") == 0;
}

int main(void)
{
	struct ui_touch t = { 0 };
	int ts, keys, tty, wait = -1, ch = -1, test, down_x = 0, swiping = 0;
	char tbuf[256];
	size_t tlen = 0;

	if (ui_open() < 0 || (ts = ui_input("touch")) < 0) {
		fprintf(stderr, "telecommande: no screen or touch\n");
		return 1;
	}
	keys = ui_input("buttons");
	tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	test = open(TEST_FIFO, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	printf("telecommande: ready\n");
	fflush(stdout);
	draw();
	if (bluetooth_on())
		wait = l2_listen(PSM);
	if (wait < 0) {
		state = NO_BT;
		printf("telecommande: no Bluetooth channel: %s\n", strerror(errno));
	} else {
		state = WAITING;
		l2_connectable();
		l2_own_addr(own);
		printf("telecommande: waiting on PSM 0x%04x\n", PSM);
	}
	fflush(stdout);
	ui_drain(ts);		/* touches made while Bluetooth came up */
	ui_drain(keys);
	for (;;) {
		struct pollfd p[5] = { { ts, POLLIN, 0 }, { keys, POLLIN, 0 }, { wait, POLLIN, 0 },
				       { ch, POLLIN, 0 }, { test, POLLIN, 0 } };
		struct input_event e;
		char m[L2_MAX + 1];
		ssize_t n;

		draw();
		poll(p, 5, -1);
		if (p[2].revents) {		/* a computer opens the channel */
			int c = accept(wait, NULL, NULL);

			if (c >= 0) {
				if (ch >= 0)
					close(ch);
				ch = c;
				state = LINKED;
				nbtn = page = 0;
				pressed = -1;
				snprintf(status, sizeof(status), "PC connecté");
				printf("telecommande: channel open\n");
				fflush(stdout);
			}
			continue;
		}
		if (p[3].revents) {
			n = recv(ch, m, L2_MAX, MSG_DONTWAIT);
			if (n > 0) {
				m[n] = 0;
				message(m);
			} else if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
				close(ch);
				ch = -1;
				state = WAITING;
				nbtn = page = 0;
				pressed = -1;
				status[0] = 0;
				printf("telecommande: channel closed\n");
				fflush(stdout);
			}
		}
		if (p[4].revents && (n = read(test, tbuf + tlen, sizeof(tbuf) - 1 - tlen)) > 0) {
			char *nl;

			tbuf[tlen += n] = 0;
			while ((nl = strchr(tbuf, '\n'))) {
				*nl = 0;
				message(tbuf);
				tlen -= nl + 1 - tbuf;
				memmove(tbuf, nl + 1, tlen + 1);
			}
			if (tlen == sizeof(tbuf) - 1)
				tlen = 0;	/* a line too long for a test */
		}
		while (keys >= 0 && read(keys, &e, sizeof(e)) == sizeof(e)) {
			if (e.type != EV_KEY || e.value != 1)
				continue;
			if (e.code == KEY_HOME) {
				printf("telecommande: back\n");
				return 0;
			}
			if (e.code == KEY_VOLUMEUP || e.code == KEY_VOLUMEDOWN)
				turn(e.code == KEY_VOLUMEUP ? 1 : -1);
		}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e))
				continue;
			if (t.down && !t.was) {
				down_x = t.x;
				swiping = 0;
				pressed = hit(t.x, t.y);
			} else if (t.down && !swiping && abs(t.x - down_x) > SWIPE_START) {
				swiping = 1;
				pressed = -1;
			} else if (!t.down && t.was) {
				if (swiping)
					turn(t.x - down_x <= -SWIPE_PX ? 1 : t.x - down_x >= SWIPE_PX ? -1 : 0);
				else if (pressed >= 0 && hit(t.x, t.y) == pressed)
					press(ch, pressed);
				pressed = -1;
			}
			t.was = t.down;
		}
	}
}
