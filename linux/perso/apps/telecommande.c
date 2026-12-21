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
 * Bluetooth is turned on ("bt on") if it is off. The buttons are a
 * vertical list, as on the home screen (initramfs/ui.h, ui_list): a tap
 * on a line, or Volume + / - then Play/pause, sends it; a drag scrolls.
 * Home goes back to the home screen, which closes the channel.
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
#define LIST_Y   24
#define LIST_B   (VH - 40)	/* above the status lines */

enum { STARTING, NO_BT, WAITING, LINKED };

static char btn[MAX_BTN][NAME_LEN], status[80], own[18] = "ADRESSE";
static int state = STARTING;
static struct ui_list list = { 0, 0, 0, -1, LIST_Y, LIST_B, 0, 0, 0 };

static uint32_t colour(int i)
{
	static const uint32_t c[] = { 0xffd9480fu, 0xff1f6febu, 0xff2d6a4fu,
				      0xff8250dfu, 0xff0f7b6cu, 0xff9a6700u };

	return c[i % 6];
}

static void draw(void)
{
	ui_rect(0, 0, VW, VH, C_BG);
	if (!list.n) {
		ui_text_wrap_c(VW / 2, 80, state == STARTING ? "Bluetooth..." : state == NO_BT ? "Pas de Bluetooth" :
			       state == WAITING ? "En attente du PC" : "PC connecté", 2, C_TEXT, VW - 16, 2);
		if (state == STARTING)
			ui_text_wrap_c(VW / 2, 140, "Mise en route, 1 minute au plus.", 1, C_DIM, VW - 16, 2);
		if (state == NO_BT)
			ui_text_c(VW / 2, 140, "Voir la tuile Test BT.", 1, C_DIM);
		if (state == WAITING) {
			ui_text_wrap_c(VW / 2, 140, "Sur le PC, dans le dossier du projet :", 1, C_DIM, VW - 16, 2);
			/* the command, cut where it reads well: 28 letters a line */
			ui_text_c(VW / 2, 176, "python3 perso/pc/", 1, C_TEXT);
			ui_text_c(VW / 2, 190, "telecommande.py", 1, C_TEXT);
			ui_text_c(VW / 2, 204, own, 1, C_TEXT);
			ui_text_c(VW / 2, 236, "Les boutons viennent du PC.", 1, C_DIM);
		}
		if (state == LINKED)
			ui_text_c(VW / 2, 140, "Aucun bouton reçu.", 1, C_DIM);
	}
	for (int i = ui_list_first(&list), y; i < list.n && (y = ui_list_y(&list, i)) < LIST_B; i++) {
		int hi = ui_list_row(&list, i, y);

		ui_round(8, y + 7, 30, 30, 7, colour(i));
		ui_glyph(11, y + 10, 0x10, 3, 0xffffffffu);
		ui_text(48, y + 14, btn[i], 2, C_TEXT, VW - 48 - 24);
		ui_glyph(VW - 18, y + 18, 0x10, 1, hi ? C_TEXT : C_DIM);
	}
	ui_list_bar(&list);
	ui_rect(0, 0, VW, LIST_Y, C_BAR);
	ui_text(8, 8, "Télécommande", 1, C_TEXT, 0);
	ui_text(VW - 8 - ui_text_w("Home : retour", 1), 8, "Home : retour", 1, C_DIM, 0);
	ui_rect(0, LIST_B, VW, VH - LIST_B, C_BG);
	ui_text_wrap(8, LIST_B + 6, status, 1, C_DIM, VW - 16, 2);
	ui_flush();
}

/* one message from the computer */
static void message(const char *m)
{
	if (!strcmp(m, "buttons")) {
		list.n = 0;
		list.pressed = -1;
		ui_list_fix(&list);
	} else if (!strncmp(m, "button ", 7) && m[7] && list.n < MAX_BTN) {
		snprintf(btn[list.n++], NAME_LEN, "%s", m + 7);
		printf("telecommande: buttons %d\n", list.n);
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
	int ts, keys, tty, wait = -1, ch = -1, test, i, redraw;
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
				list.n = 0;
				ui_list_fix(&list);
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
				list.n = 0;
				ui_list_fix(&list);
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
			if (e.type == EV_KEY && e.value == 1 && e.code == KEY_HOME) {
				printf("telecommande: back\n");
				return 0;
			}
			if ((i = ui_list_key(&list, &e, &redraw)) >= 0)
				press(ch, i);
		}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e))
				continue;
			if ((i = ui_list_touch(&list, &t, &redraw)) >= 0)
				press(ch, i);
			t.was = t.down;
		}
	}
}
