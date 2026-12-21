// SPDX-License-Identifier: GPL-2.0
/*
 * musique: the iPod as a remote for the music of a phone, over Bluetooth
 * (AVRCP). The phone keeps playing and keeps the sound: the iPod shows the
 * title, the artist and where the song is, and sends play / pause, next,
 * previous and the volume keys. Nothing to install on the phone (Android;
 * Spotify, YouTube Music, ... any app that shows its controls on the lock
 * screen). The keys go as a keyboard's media keys (HID), which Android
 * takes from a device without an audio link; btmedia says "hid on" when
 * they are linked. Held upright, Home below the screen.
 *
 * The Bluetooth side is btmedia (bt/btmedia.c, in the Bluetooth programs):
 * this app starts it with pipes, reads one line per change and writes one
 * command per touch. linux/docs/MUSIQUE.md says how to pair a phone and
 * what each screen means.
 *
 *   touch   |<<  previous   >||  play / pause   >>|  next
 *           a swipe on the title: left next, right previous
 *   keys    Play/Pause: play / pause   Volume + / -: the phone's volume
 *           Home: back to the home screen (the phone stays linked)
 *
 * For tests: lines written to the FIFO /tmp/musique.test, if it is there
 * when the app starts, are taken as lines from btmedia (screenshots in
 * NanoEmu, which has no Bluetooth).
 */
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>

#include "ui.h"

#define BTMEDIA   "/tmp/bt/bin/btmedia"
#define TEST_FIFO "/tmp/musique.test"

#define C_BG     0xff0d1117u
#define C_BAR    0xff161b22u
#define C_TEXT   0xffe6edf3u
#define C_DIM    0xff8b949eu
#define C_ACCENT 0xff1db954u
#define C_BTN    0xff21262du
#define C_BTN_ON 0xff30363du
#define C_TRACK  0xff30363du

/* three buttons along the bottom */
#define BW 70
#define BH 64
#define BY 306
#define BX(i) (8 + (i) * (BW + 7))
#define SWIPE_PX 48
#define ART_Y 54		/* the square where a cover would be */
#define ART_S 120

enum { STARTING, NO_BT, NOPHONE, CONNECTING, PAIRING, LINKED, FAILED };

static int state = STARTING, pressed = -1, playing, visible = -1;
static int hid = -1;		/* the media keys: 1 linked, 0 not yet, -2 impossible, -1 not said */
static char title[128], artist[128], album[128], player[48], phone[64], phone_addr[18];
static char newphone[18], info[96], toast[32], bt_name[40] = "iPod nano", pin[20] = "0000";
static unsigned long duration, position, pos_at, toast_until, newphone_at;

/* /etc/nanopen.env: the name others see, the PIN (for the help text) */
static void read_env(void)
{
	FILE *f = fopen("/etc/nanopen.env", "r");
	char l[96];

	while (f && fgets(l, sizeof(l), f)) {
		char *v = strchr(l, '='), *e;

		if (!v)
			continue;
		*v++ = 0;
		v[strcspn(v, "\r\n")] = 0;
		if (*v == '\'' && (e = strrchr(v + 1, '\'')))
			*e = 0, v++;
		if (!strcmp(l, "NANOPEN_BT_NAME"))
			snprintf(bt_name, sizeof(bt_name), "%s", v);
		else if (!strcmp(l, "NANOPEN_BT_PIN"))
			snprintf(pin, sizeof(pin), "%s", v);
	}
	if (f)
		fclose(f);
}

static void mmss(char *b, size_t n, unsigned long ms)
{
	unsigned long s = ms / 1000;

	snprintf(b, n, "%lu:%02lu", s / 60, s % 60);
}

/* where the song is now: the phone tells changes only, the rest is counted */
static unsigned long now_pos(void)
{
	unsigned long p = position + (playing ? ui_ms() - pos_at : 0);

	return duration && p > duration ? duration : p;
}

/* the button icons, drawn: |<<  >  ||  >>| */
static void tri(int x, int y, int h, int right, uint32_t c)
{
	for (int i = 0; i < h; i++) {
		int w = (i < h / 2 ? i : h - 1 - i) + 1;

		ui_rect(right ? x : x + h / 2 - w, y + i, w, 1, c);
	}
}

static void icon(int i, uint32_t c)
{
	int cx = BX(i) + BW / 2, cy = BY + BH / 2, h = 26;

	if (i == 0) {
		ui_rect(cx - 17, cy - h / 2, 4, h, c);
		tri(cx - 13, cy - h / 2, h, 0, c);
		tri(cx + 0, cy - h / 2, h, 0, c);
	} else if (i == 2) {
		tri(cx - 13, cy - h / 2, h, 1, c);
		tri(cx + 0, cy - h / 2, h, 1, c);
		ui_rect(cx + 13, cy - h / 2, 4, h, c);
	} else if (playing) {
		ui_rect(cx - 10, cy - h / 2, 7, h, c);
		ui_rect(cx + 3, cy - h / 2, 7, h, c);
	} else {
		tri(cx - 6, cy - h / 2, h, 1, c);
	}
}

/* centred text that may be too long: cut with ".." */
static void line_c(int y, const char *s, int sc, uint32_t c)
{
	if (ui_text_w(s, sc) <= VW - 16)
		ui_text_c(VW / 2, y, s, sc, c);
	else
		ui_text(8, y, s, sc, c, VW - 16);
}

/* centred lines, cut between words; returns the height used */
static int para(int y, const char *s, int sc, uint32_t c, int lines)
{
	return ui_text_wrap_c(VW / 2, y, s, sc, c, VW - 16, lines);
}

static void draw_linked(void)
{
	char a[16], b[16], l[96];
	unsigned long p = now_pos();
	int w, y;

	if (toast[0] && ui_ms() < toast_until) {
		line_c(34, toast, 1, C_ACCENT);
	} else {
		snprintf(l, sizeof(l), "%s", playing ? "Lecture" : "En pause");
		ui_text(8, 34, player[0] ? player : phone[0] ? phone : "Téléphone", 1, C_DIM,
			VW - 24 - ui_text_w(l, 1));
		ui_text(VW - 8 - ui_text_w(l, 1), 34, l, 1, playing ? C_ACCENT : C_DIM, 0);
	}
	if (newphone[0] && ui_ms() - newphone_at < 30000) {
		/* in the cover's place for 30 s: the address to keep */
		y = ART_Y + 16 + para(ART_Y + 16, "Au prochain démarrage, dans .env :", 1, C_ACCENT, 2);
		line_c(y + 8, "NANOPEN_PHONE=", 1, C_ACCENT);
		line_c(y + 22, newphone, 1, C_ACCENT);
	} else {
		ui_round((VW - ART_S) / 2, ART_Y, ART_S, ART_S, 14, C_BTN);
		ui_glyph((VW - 64) / 2, ART_Y + (ART_S - 64) / 2, 0x0e, 8, playing ? C_ACCENT : C_TRACK);
	}
	y = ART_Y + ART_S + 14;
	if (!title[0] && !artist[0]) {
		line_c(y, "Rien en cours", 2, C_TEXT);
		para(y + 28, "Lance la musique sur le téléphone, ou touche lecture.", 1, C_DIM, 2);
	} else {
		para(y, title, 2, C_TEXT, 2);
		line_c(y + 52, artist, 1, C_DIM);
		line_c(y + 66, album, 1, C_DIM);
	}
	/* where the song is, only when the phone gives the song's length: to a
	 * device that is not its audio output, Android may give 0 and
	 * "paused" whatever plays (seen with an Android phone) */
	if (duration) {
		ui_round(8, 274, VW - 16, 6, 3, C_TRACK);
		w = (int)((unsigned long long)(VW - 16) * p / duration);
		if (w > 0)
			ui_round(8, 274, w < 6 ? 6 : w, 6, 3, C_ACCENT);
		mmss(a, sizeof(a), p);
		ui_text(8, 286, a, 1, C_DIM, 0);
		mmss(b, sizeof(b), duration);
		ui_text(VW - 8 - ui_text_w(b, 1), 286, b, 1, C_DIM, 0);
	}
	for (int i = 0; i < 3; i++) {
		ui_round(BX(i), BY, BW, BH, 12, i == pressed ? C_BTN_ON : i == 1 ? 0xff238636u : C_BTN);
		icon(i, 0xffffffffu);
	}
	/* the keys need HID (bt/btmedia.c): say how to get it */
	if (hid == 0)
		para(BY + BH + 12, "Pour pause, suivant et volume : sur le téléphone, Bluetooth, "
		     "iPod nano, Connecter.", 1, C_DIM, 4);
	else if (hid == -2)
		para(BY + BH + 12, "Touches indisponibles : voir /tmp/btmedia.log", 1, C_DIM, 3);
}

static void draw_waiting(void)
{
	char b1[96] = "", b2[96] = "";
	const char *big = "", *l1 = "", *l2 = "", *l3 = "";
	int y;

	switch (state) {
	case STARTING:
		big = "Bluetooth...";
		l1 = "Mise en route, 1 minute au plus.";
		break;
	case NO_BT:
		big = "Pas de Bluetooth";
		l1 = "Voir la tuile Test BT.";
		break;
	case NOPHONE:
		big = "Associe ton téléphone";
		l1 = "Sur le téléphone : Réglages, Bluetooth, associer un appareil,";
		snprintf(b1, sizeof(b1), "puis \"%s\".", bt_name);
		l2 = b1;
		if (visible == 0)
			snprintf(b2, sizeof(b2), "Visible tant que l'app est ouverte. Code : %s", pin);
		else if (visible > 0)
			snprintf(b2, sizeof(b2), "Visible %d min. Code s'il en demande un : %s",
				 (visible + 59) / 60, pin);
		l3 = b2;
		break;
	case CONNECTING:
		big = "Connexion...";
		l1 = phone;
		l2 = "Le Bluetooth du téléphone doit être allumé.";
		break;
	case PAIRING:
		big = "Association...";
		l1 = phone;
		l2 = "Accepte la demande sur le téléphone.";
		break;
	case FAILED:
		big = "Pas de liaison";
		l1 = phone;
		l2 = info;
		l3 = "Nouvel essai toutes les 15 secondes.";
		break;
	}
	y = 80 + para(80, big, 2, C_TEXT, 2) + 20;
	y += para(y, l1, 1, C_DIM, 3) + 6;
	y += para(y, l2, 1, C_DIM, 3) + 6;
	para(y, l3, 1, C_DIM, 3);
	if (newphone[0]) {
		y = 300 + para(300, "Pour le retrouver au prochain démarrage, dans .env :", 1, C_DIM, 2);
		line_c(y + 6, "NANOPEN_PHONE=", 1, C_ACCENT);
		line_c(y + 20, newphone, 1, C_ACCENT);
	}
}

static void draw(void)
{
	ui_rect(0, 0, VW, VH, C_BG);
	ui_rect(0, 0, VW, 24, C_BAR);
	ui_text(8, 8, "Musique", 1, C_TEXT, 0);
	ui_text(VW - 8 - ui_text_w("Home : retour", 1), 8, "Home : retour", 1, C_DIM, 0);
	if (state == LINKED)
		draw_linked();
	else
		draw_waiting();
	ui_flush();
}

/* one line from btmedia (see bt/btmedia.c) */
static void message(char *m)
{
	char *v = strchr(m, ' ');

	if (v)
		*v++ = 0;
	else
		v = m + strlen(m);
	if (!strcmp(m, "state")) {
		state = !strcmp(v, "nophone") ? NOPHONE : !strcmp(v, "pairing") ? PAIRING :
			!strcmp(v, "linked") ? LINKED : !strcmp(v, "failed") ? FAILED : CONNECTING;
		if (state != LINKED)
			playing = 0;
	} else if (!strcmp(m, "phone")) {
		char *n = strchr(v, ' ');

		snprintf(phone_addr, sizeof(phone_addr), "%.17s", v);
		snprintf(phone, sizeof(phone), "%s", n && n[1] ? n + 1 : phone_addr);
	} else if (!strcmp(m, "newphone")) {
		snprintf(newphone, sizeof(newphone), "%.17s", v);
		newphone_at = ui_ms();
	} else if (!strcmp(m, "visible")) {
		visible = atoi(v);
	} else if (!strcmp(m, "info")) {
		snprintf(info, sizeof(info), "%s", v);
	} else if (!strcmp(m, "player")) {
		snprintf(player, sizeof(player), "%s", v);
	} else if (!strcmp(m, "status")) {
		position = now_pos();
		pos_at = ui_ms();
		playing = !strcmp(v, "playing") || !strcmp(v, "forward-seek") || !strcmp(v, "reverse-seek");
	} else if (!strcmp(m, "track")) {
		title[0] = artist[0] = album[0] = 0;
		duration = position = 0;
		pos_at = ui_ms();
	} else if (!strcmp(m, "title")) {
		snprintf(title, sizeof(title), "%s", v);
	} else if (!strcmp(m, "artist")) {
		snprintf(artist, sizeof(artist), "%s", v);
	} else if (!strcmp(m, "album")) {
		snprintf(album, sizeof(album), "%s", v);
	} else if (!strcmp(m, "duration")) {
		duration = strtoul(v, NULL, 10);
	} else if (!strcmp(m, "position")) {
		position = strtoul(v, NULL, 10);
		pos_at = ui_ms();
	} else if (!strcmp(m, "hid")) {
		hid = !strcmp(v, "on") ? 1 : !strcmp(v, "off") ? 0 : -2;
	}
}

/* lines of a pipe or the test FIFO, kept until their end arrives */
struct lines {
	char b[512];
	size_t n;
};

static int read_lines(int fd, struct lines *l)
{
	ssize_t n = read(fd, l->b + l->n, sizeof(l->b) - 1 - l->n);
	char *nl;

	if (n <= 0)
		return n == 0 || errno != EAGAIN ? -1 : 0;
	l->b[l->n += n] = 0;
	while ((nl = strchr(l->b, '\n'))) {
		*nl = 0;
		message(l->b);
		l->n -= nl + 1 - l->b;
		memmove(l->b, nl + 1, l->n + 1);
	}
	if (l->n == sizeof(l->b) - 1)
		l->n = 0;	/* a line too long: dropped */
	return 0;
}

static pid_t helper = -1;
static int to_helper = -1;

/* btmedia with the values of .env, its stderr in /tmp/btmedia.log */
static int start_helper(void)
{
	int in[2], out[2];

	if (pipe(in) || pipe(out))
		return -1;
	helper = fork();
	if (helper < 0)
		return -1;
	if (!helper) {
		int log = open("/tmp/btmedia.log", O_WRONLY | O_CREAT | O_TRUNC, 0644);

		dup2(in[0], 0);
		dup2(out[1], 1);
		if (log >= 0)
			dup2(log, 2);
		execl("/bin/sh", "sh", "-c",
		      "set -a; [ -r /etc/nanopen.env ] && . /etc/nanopen.env; exec " BTMEDIA, (char *)NULL);
		_exit(127);
	}
	close(in[0]);
	close(out[1]);
	to_helper = in[1];
	fcntl(out[0], F_SETFL, O_NONBLOCK);
	fcntl(out[0], F_SETFD, FD_CLOEXEC);
	fcntl(to_helper, F_SETFD, FD_CLOEXEC);
	return out[0];
}

static void stop_helper(void)
{
	if (helper <= 0)
		return;
	if (to_helper >= 0 && write(to_helper, "quit\n", 5) < 0)
		kill(helper, SIGTERM);
	for (int i = 0; i < 20 && waitpid(helper, NULL, WNOHANG) == 0; i++)
		usleep(50000);
	if (waitpid(helper, NULL, WNOHANG) == 0) {
		kill(helper, SIGKILL);
		waitpid(helper, NULL, 0);
	}
	helper = -1;
}

static void send_cmd(const char *c, const char *shown)
{
	char l[16];
	int n = snprintf(l, sizeof(l), "%s\n", c);

	if (state != LINKED || to_helper < 0 || write(to_helper, l, n) != n) {
		snprintf(toast, sizeof(toast), "Pas de téléphone relié");
	} else {
		snprintf(toast, sizeof(toast), "%s", shown);
		/* shown at once; the phone confirms (or not) a moment later */
		if (!strcmp(c, "toggle")) {
			position = now_pos();
			pos_at = ui_ms();
			playing = !playing;
		}
	}
	toast_until = ui_ms() + 1500;
	printf("musique: %s\n", c);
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

static int hit(int x, int y)
{
	for (int i = 0; i < 3; i++)
		if (x >= BX(i) && x < BX(i) + BW && y >= BY && y < BY + BH)
			return i;
	return -1;
}

static void button(int i)
{
	static const char *const cmd[] = { "prev", "toggle", "next" };
	static const char *const shown[] = { "Précédent", "Lecture / pause", "Suivant" };

	send_cmd(cmd[i], shown[i]);
}

int main(void)
{
	struct ui_touch t = { 0 };
	struct lines from_helper = { 0 }, from_test = { 0 };
	int ts, keys, tty, test, hfd = -1, down_x = 0, down_y = 0;

	signal(SIGPIPE, SIG_IGN);
	if (ui_open() < 0 || (ts = ui_input("touch")) < 0) {
		fprintf(stderr, "musique: no screen or touch\n");
		return 1;
	}
	keys = ui_input("buttons");
	tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	read_env();
	test = open(TEST_FIFO, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	printf("musique: ready\n");
	fflush(stdout);
	draw();
	if (test < 0) {
		if (!bluetooth_on() || access(BTMEDIA, X_OK) || (hfd = start_helper()) < 0) {
			state = NO_BT;
			printf("musique: no Bluetooth\n");
		} else {
			state = CONNECTING;
			printf("musique: btmedia started\n");
		}
		fflush(stdout);
	}
	ui_drain(ts);		/* touches made while Bluetooth came up */
	ui_drain(keys);
	for (;;) {
		struct pollfd p[4] = { { ts, POLLIN, 0 }, { keys, POLLIN, 0 }, { hfd, POLLIN, 0 },
				       { test, POLLIN, 0 } };
		struct input_event e;

		draw();
		/* the clock of the song and the short messages move on their own */
		poll(p, 4, playing || (toast[0] && ui_ms() < toast_until) ? 250 : 1000);
		if (hfd >= 0 && p[2].revents && read_lines(hfd, &from_helper) < 0) {
			close(hfd);
			hfd = -1;
			stop_helper();
			state = NO_BT;	/* btmedia ended: Bluetooth went off */
			printf("musique: btmedia ended\n");
			fflush(stdout);
		}
		if (test >= 0 && p[3].revents)
			read_lines(test, &from_test);
		while (keys >= 0 && read(keys, &e, sizeof(e)) == sizeof(e)) {
			if (e.type != EV_KEY || e.value == 0)
				continue;
			if (e.code == KEY_HOME && e.value == 1) {
				stop_helper();
				printf("musique: back\n");
				return 0;
			}
			if (e.code == KEY_PLAYPAUSE && e.value == 1)
				send_cmd("toggle", "Lecture / pause");
			/* held: repeats, as on the phone */
			if (e.code == KEY_VOLUMEUP)
				send_cmd("volup", "Volume +");
			if (e.code == KEY_VOLUMEDOWN)
				send_cmd("voldown", "Volume -");
		}
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e))
				continue;
			if (t.down && !t.was) {
				down_x = t.x;
				down_y = t.y;
				pressed = state == LINKED ? hit(t.x, t.y) : -1;
			} else if (!t.down && t.was) {
				int dx = t.x - down_x;

				if (state == LINKED && down_y < BY && (dx <= -SWIPE_PX || dx >= SWIPE_PX))
					button(dx < 0 ? 2 : 0);
				else if (pressed >= 0 && hit(t.x, t.y) == pressed)
					button(pressed);
				pressed = -1;
			}
			t.was = t.down;
		}
	}
}
