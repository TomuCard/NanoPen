// SPDX-License-Identifier: GPL-2.0
/*
 * btnotif: the phone's notifications on the iPod, over Bluetooth. The
 * Android app of this repository (android/) sends each one as a line of
 * JSON on an RFCOMM link (a serial port, as SPP, with its own UUID):
 *
 *   {"app":"WhatsApp","title":"Alice","text":"Coffee at 8? I'm near the café","time":"14:32"}
 *
 * Each one is kept in NOTIF_FILE, the last NOTIF_MAX (initramfs/notif.h:
 * in /tmp, so in RAM only, gone at restart), and shown for 5 seconds as a
 * banner at the top of the screen, over whatever program is open. The
 * Notifications app (perso/apps/notifications.c) lists them.
 * linux/docs/NOTIFS.md says how to set the phone up.
 *
 *   btnotif      waits for the phone. "bt on" starts it (unless
 *                NANOPEN_NOTIFS=0 in .env), "bt off" stops it; its
 *                messages go to /tmp/btnotif.log
 *   btnotif -    takes the lines from its input instead, no Bluetooth:
 *                echo '{"title":"Essai"}' | btnotif -
 *
 * How: bluetoothd announces the service (SDP: NOTIF_UUID on RFCOMM channel
 * NOTIF_CHANNEL), waits on the channel and hands each connection's socket
 * over (Profile1.NewConnection), as for btserial. The iPod is made
 * connectable (it answers a device that calls its address; "bt on" leaves
 * it deaf), not visible to a search. A new connection from
 * the phone replaces the one before (a link that died unnoticed).
 *
 * At start it calls the phone first (call_phone()): NANOPEN_PHONE of .env,
 * else each paired phone ("bt on" brings the pairings back from the iPod's
 * disk, perso/pc/bt-keys.py). The app sees the iPod's call and connects at
 * once, rather than at its next try. No answer: the iPod waits for the
 * phone, as without the call.
 * Answers to the phone, one line each: "nanopen notifs 1" once connected,
 * "ok" for each notification kept, "err" for a line that is not one. An
 * empty line is not answered: the phone may send one to check the link.
 *
 * What the screen's font cannot draw is made plain: typographic quotes,
 * dashes and spaces become ASCII ones, an emoji (however many code points)
 * one smiley, line ends spaces.
 *
 * Security: the link needs a paired phone (RequireAuthentication, so it is
 * encrypted). Connectable, the iPod can be called by any device that knows
 * its address, as with the Remote and PC link tiles. What the phone sends
 * is only shown, never run; the log names the app, not what the
 * notification says.
 *
 * Memory: no new library (a name of the btserial program, which holds
 * libdbus); 4 KB for a line, 150 KB for the banner's pixels.
 */
#include "btdbus.h"
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ui.h"		/* the drawing helpers, into the banner's buffer; notif.h */
#include "../perso/l2cap.h"	/* l2_connect(): the call to the phone */

#define NOTIF_UUID	"50f43fba-829d-48c2-b8e3-89b2e362d6cf"
#define NOTIF_PATH	"/nanopen/notifs"
#define NOTIF_CHANNEL	3
#define LINE_BYTES	4096	/* a longer line is dropped */
#define BANNER_MS	5000
#ifndef KEYS_DIR
#define KEYS_DIR	"/var/lib/bluetooth"	/* bluetoothd's pairings */
#endif
#define CALL_MAX	4	/* phones called at start, at most */
#define CALL_HOLD_S	3	/* the call's link stays up that long, for the phone */

#define C_EDGE  0xff444c56u
#define C_CARD  0xff22272eu
#define C_APP   0xff58a6ffu
#define C_TITLE 0xffe6edf3u
#define C_BODY  0xffadbac7u
#define C_TIME  0xff8b949eu

struct notif {
	char time[NOTIF_TIME], app[NOTIF_APP], title[NOTIF_TITLE], text[NOTIF_TEXT];
};

static int conn = -1;		/* the phone's RFCOMM socket, or -1 */
static char peer[18];
static volatile sig_atomic_t stop;

static void on_signal(int s)
{
	(void)s;
	stop = 1;
}

/* ---------- JSON, one flat object a line ---------- */

/* a string being decoded: UTF-8, cut between letters when full */
struct sbuf {
	char *b;
	size_t n, len;
	int full, space, emoji;
};

static void put(struct sbuf *s, const char *p, size_t k)
{
	if (s->full || s->len + k >= s->n) {
		s->full = 1;
		return;
	}
	memcpy(s->b + s->len, p, k);
	s->len += k;
	s->b[s->len] = 0;
}

static int in(unsigned c, unsigned lo, unsigned hi)
{
	return c >= lo && c <= hi;
}

/* one letter, as the font can show it (ui.h's ui_next() maps the Latin-1
 * letters and U+263A, the smiley; anything else would be '?') */
static void put_cp(struct sbuf *s, unsigned c)
{
	static const struct { unsigned c; const char *s; } plain[] = {
		{ 0x2018, "'" }, { 0x2019, "'" }, { 0x201a, "'" }, { 0x201b, "'" }, { 0x2032, "'" },
		{ 0x02bc, "'" }, { 0x201c, "\"" }, { 0x201d, "\"" }, { 0x201e, "\"" },
		{ 0x201f, "\"" }, { 0x2033, "\"" }, { 0x2026, "..." }, { 0x20ac, "EUR" },
		{ 0x2212, "-" },
	};
	char u[4];
	int k;

	if (c <= 0x20 || c == 0x7f || c == 0xa0 || in(c, 0x2000, 0x200a) || c == 0x2028 ||
	    c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000) {
		if (s->len && !s->space)	/* spaces and line ends: one space */
			put(s, " ", 1);
		s->space = 1;
		s->emoji = 0;
		return;
	}
	/* joiners, variation selectors, skin tones, tags: nothing to draw */
	if (in(c, 0x200b, 0x200f) || in(c, 0x2060, 0x2064) || in(c, 0xfe00, 0xfe0f) || c == 0xfeff ||
	    c == 0x20e3 || in(c, 0x1f3fb, 0x1f3ff) || in(c, 0xe0000, 0xe007f) || in(c, 0xd800, 0xdfff))
		return;
	if (in(c, 0x1f000, 0x1faff) || in(c, 0x2600, 0x27bf) || in(c, 0x2b00, 0x2bff) ||
	    in(c, 0x2300, 0x23ff)) {
		if (!s->emoji)
			put(s, "\xe2\x98\xba", 3);	/* U+263A */
		s->emoji = 1;
		s->space = 0;
		return;
	}
	s->space = s->emoji = 0;
	if (in(c, 0x2010, 0x2015)) {
		put(s, "-", 1);
		return;
	}
	for (unsigned i = 0; i < sizeof(plain) / sizeof(plain[0]); i++)
		if (plain[i].c == c) {
			put(s, plain[i].s, strlen(plain[i].s));
			return;
		}
	if (c < 0x80) {
		u[0] = (char)c;
		k = 1;
	} else if (c < 0x800) {
		u[0] = (char)(0xc0 | c >> 6);
		u[1] = (char)(0x80 | (c & 0x3f));
		k = 2;
	} else if (c < 0x10000) {
		u[0] = (char)(0xe0 | c >> 12);
		u[1] = (char)(0x80 | (c >> 6 & 0x3f));
		u[2] = (char)(0x80 | (c & 0x3f));
		k = 3;
	} else if (c < 0x110000) {
		u[0] = (char)(0xf0 | c >> 18);
		u[1] = (char)(0x80 | (c >> 12 & 0x3f));
		u[2] = (char)(0x80 | (c >> 6 & 0x3f));
		u[3] = (char)(0x80 | (c & 0x3f));
		k = 4;
	} else {
		return;
	}
	put(s, u, k);
}

/* the next letter of raw UTF-8; a broken sequence is one byte, '?' */
static const char *utf8(const char *p, unsigned *c)
{
	unsigned char b = (unsigned char)*p;
	int more = b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : b >= 0xc0 ? 1 : 0;
	unsigned v = more ? b & (0x3fu >> more) : b;

	if ((b >= 0x80 && b < 0xc0) || b >= 0xf8) {
		*c = '?';
		return p + 1;
	}
	for (int i = 1; i <= more; i++) {
		if ((p[i] & 0xc0) != 0x80) {
			*c = '?';
			return p + 1;
		}
		v = v << 6 | (p[i] & 0x3f);
	}
	*c = v;
	return p + 1 + more;
}

static int hex4(const char *p, unsigned *v)
{
	*v = 0;
	for (int i = 0; i < 4; i++) {
		int c = p[i], d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
				  c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;

		if (d < 0)
			return -1;
		*v = *v << 4 | (unsigned)d;
	}
	return 0;
}

/* a JSON string, p just after its opening quote, decoded into out (n
 * bytes); returns what follows the closing quote, NULL if broken */
static const char *json_str(const char *p, char *out, size_t n)
{
	struct sbuf s = { out, n, 0, 0, 0, 0 };
	unsigned c, lo;

	out[0] = 0;
	while (*p && *p != '"') {
		if (*p != '\\') {
			p = utf8(p, &c);
		} else if (p[1] == 'u') {
			if (hex4(p + 2, &c))
				return NULL;
			p += 6;
			if (in(c, 0xd800, 0xdbff) && p[0] == '\\' && p[1] == 'u' && !hex4(p + 2, &lo) &&
			    in(lo, 0xdc00, 0xdfff)) {
				c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00);
				p += 6;
			}
		} else if (p[1] && strchr("\"\\/", p[1])) {
			c = (unsigned char)p[1];
			p += 2;
		} else if (p[1] && strchr("bfnrt", p[1])) {
			c = ' ';
			p += 2;
		} else {
			return NULL;
		}
		put_cp(&s, c);
	}
	if (*p != '"')
		return NULL;
	while (s.len && out[s.len - 1] == ' ')
		out[--s.len] = 0;
	return p + 1;
}

static const char *ws(const char *p)
{
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
		p++;
	return p;
}

/* any JSON value (a number, true, an object...): what follows it, or NULL */
static const char *skip_value(const char *p, int depth)
{
	char tmp[8];

	p = ws(p);
	if (*p == '"')
		return json_str(p + 1, tmp, sizeof(tmp));
	if (*p == '{' || *p == '[') {
		char close = *p == '{' ? '}' : ']';

		if (depth > 8)
			return NULL;
		p = ws(p + 1);
		if (*p == close)
			return p + 1;
		for (;;) {
			if (close == '}') {
				p = ws(p);
				if (*p != '"' || !(p = json_str(p + 1, tmp, sizeof(tmp))))
					return NULL;
				p = ws(p);
				if (*p++ != ':')
					return NULL;
			}
			if (!(p = skip_value(p, depth + 1)))
				return NULL;
			p = ws(p);
			if (*p == ',')
				p++;
			else if (*p == close)
				return p + 1;
			else
				return NULL;
		}
	}
	if (!*p || !strchr("-0123456789tfn", *p))
		return NULL;
	while (*p && !strchr(",}] \t\r\n", *p))
		p++;
	return p;
}

/* {"app":..,"title":..,"text":..,"time":..}, other members ignored: 0, or
 * -1 when the line is not such an object, or has neither title nor text */
static int parse(const char *p, struct notif *n)
{
	memset(n, 0, sizeof(*n));
	p = ws(p);
	if (*p++ != '{')
		return -1;
	if (*(p = ws(p)) == '}')
		return -1;
	for (;;) {
		char key[12], *to = NULL;
		size_t size = 0;

		p = ws(p);
		if (*p != '"' || !(p = json_str(p + 1, key, sizeof(key))))
			return -1;
		p = ws(p);
		if (*p++ != ':')
			return -1;
		p = ws(p);
		if (!strcmp(key, "app"))
			to = n->app, size = sizeof(n->app);
		else if (!strcmp(key, "title"))
			to = n->title, size = sizeof(n->title);
		else if (!strcmp(key, "text"))
			to = n->text, size = sizeof(n->text);
		else if (!strcmp(key, "time"))
			to = n->time, size = sizeof(n->time);
		p = to && *p == '"' ? json_str(p + 1, to, size) : skip_value(p, 0);
		if (!p)
			return -1;
		p = ws(p);
		if (*p == '}')
			break;
		if (*p++ != ',')
			return -1;
	}
	return n->title[0] || n->text[0] ? 0 : -1;
}

/* ---------- the list, in RAM (/tmp) ---------- */

/* the new one first, then the newest NOTIF_MAX - 1 of the file */
static void store(const struct notif *n)
{
	FILE *old = fopen(NOTIF_FILE, "r"), *f = fopen(NOTIF_FILE ".new", "w");
	char line[2048];
	int k = 1, whole = 1;

	if (!f) {
		fprintf(stderr, "btnotif: %s: %s\n", NOTIF_FILE, strerror(errno));
		if (old)
			fclose(old);
		return;
	}
	fprintf(f, "%s\t%s\t%s\t%s\n", n->time, n->app, n->title, n->text);
	while (old && k < NOTIF_MAX && fgets(line, sizeof(line), old)) {
		int ends = strchr(line, '\n') != NULL;

		if (whole && ends) {	/* a line too long for line[] is left out */
			fputs(line, f);
			k++;
		}
		whole = ends;
	}
	if (old)
		fclose(old);
	if (fclose(f) || rename(NOTIF_FILE ".new", NOTIF_FILE))
		fprintf(stderr, "btnotif: %s: %s\n", NOTIF_FILE, strerror(errno));
}

static void set_state(const char *addr)
{
	FILE *f = fopen(NOTIF_STATE ".new", "w");

	if (!f)
		return;
	if (addr)
		fprintf(f, "linked %s\n", addr);
	else
		fprintf(f, "waiting\n");
	if (fclose(f) == 0)
		rename(NOTIF_STATE ".new", NOTIF_STATE);
}

/* ---------- the banner ---------- */

static uint32_t *fb;		/* the screen, or NULL: no banner */
static int fb_stride;
static uint32_t under[VW * BANNER_H], shown[VW * BANNER_H];
static unsigned long banner_until;	/* 0: none shown */

static void screen_open(void)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);

	if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f) ||
	    v.xres != VW || v.yres != VH || v.bits_per_pixel != 32) {
		fprintf(stderr, "btnotif: no 240x432 screen: no banner\n");
	} else {
		fb_stride = f.line_length / 4;
		fb = mmap(0, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (fb == MAP_FAILED)
			fb = NULL;
	}
	if (fd >= 0)
		close(fd);
}

static void fb_get(uint32_t *b)
{
	for (int y = 0; y < BANNER_H; y++)
		memcpy(b + y * VW, fb + y * fb_stride, VW * 4);
}

static void fb_put(const uint32_t *b)
{
	for (int y = 0; y < BANNER_H; y++)
		memcpy(fb + y * fb_stride, b + y * VW, VW * 4);
}

static int fb_is(const uint32_t *b)
{
	for (int y = 0; y < BANNER_H; y++)
		if (memcmp(fb + y * fb_stride, b + y * VW, VW * 4))
			return 0;
	return 1;
}

/* the card, over what the screen had (its corners show through) */
static void banner_draw(const struct notif *n)
{
	const char *title = n->title[0] ? n->title : n->text, *body = n->title[0] ? n->text : "";
	int tw = n->time[0] ? ui_text_w(n->time, 1) : 0;

	memcpy(shown, under, sizeof(shown));
	ui_back = shown;	/* ui.h draws into the banner's rows only: y < BANNER_H */
	ui_stride = VW;
	ui_round(4, 4, VW - 8, BANNER_H - 8, 9, C_EDGE);
	ui_round(5, 5, VW - 10, BANNER_H - 10, 8, C_CARD);
	ui_text(14, 12, n->app[0] ? n->app : "Notification", 1, C_APP, VW - 28 - (tw ? tw + 8 : 0));
	if (tw)
		ui_text(VW - 14 - tw, 12, n->time, 1, C_TIME, 0);
	ui_text(14, 24, title, 2, C_TITLE, VW - 28);
	ui_text_wrap(14, 46, body, 1, C_BODY, VW - 28, 2);
}

static void banner_show(const struct notif *n)
{
	int fd;

	if (!fb)
		return;
	/* first the file: the other programs stop drawing these rows */
	fd = open(BANNER_FILE, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
	if (fd >= 0)
		close(fd);
	utimensat(AT_FDCWD, BANNER_FILE, NULL, 0);
	/* what to put back: the screen's, not a banner still up */
	if (!banner_until || !fb_is(shown))
		fb_get(under);
	banner_draw(n);
	fb_put(shown);
	banner_until = ui_ms() + BANNER_MS;
}

static void banner_end(void)
{
	if (!banner_until)
		return;
	banner_until = 0;
	unlink(BANNER_FILE);
	/* put back what it covered, unless a program drew there meanwhile */
	if (fb_is(shown))
		fb_put(under);
}

/* ---------- the link ---------- */

static struct {
	char b[LINE_BYTES];
	size_t n;
	int skip;		/* in a line too long: dropped up to its end */
} from;

static void line(char *s, int answer)
{
	struct notif n;
	const char *a = "ok\n";

	s[strcspn(s, "\r")] = 0;
	if (!*ws(s))
		return;
	if (parse(s, &n)) {
		a = "err\n";
		fprintf(stderr, "btnotif: not a notification (%zu bytes)\n", strlen(s));
	} else {
		store(&n);
		banner_show(&n);
		fprintf(stderr, "btnotif: from %s\n", n.app[0] ? n.app : "?");
	}
	if (answer >= 0 && write(answer, a, strlen(a)) < 0)
		fprintf(stderr, "btnotif: answer not sent: %s\n", strerror(errno));
}

/* what came in; each whole line is a notification. -1: the end */
static int feed(int fd, int answer)
{
	ssize_t r = read(fd, from.b + from.n, sizeof(from.b) - 1 - from.n);
	char *nl;

	if (r < 0 && (errno == EAGAIN || errno == EINTR))
		return 0;
	if (r <= 0)
		return -1;
	from.n += r;
	from.b[from.n] = 0;
	while ((nl = memchr(from.b, '\n', from.n))) {
		*nl = 0;
		if (!from.skip)
			line(from.b, answer);
		from.skip = 0;
		from.n -= nl + 1 - from.b;
		memmove(from.b, nl + 1, from.n + 1);
	}
	if (from.n == sizeof(from.b) - 1) {
		fprintf(stderr, "btnotif: line too long, dropped\n");
		from.n = 0;
		from.skip = 1;
	}
	return 0;
}

static void hang_up(const char *why)
{
	if (conn < 0)
		return;
	close(conn);
	conn = -1;
	fprintf(stderr, "btnotif: %s %s\n", peer, why);
	set_state(NULL);
}

/* org.bluez.Profile1: bluetoothd hands over each connection's socket */
static DBusHandlerResult profile(DBusConnection *c, DBusMessage *msg, void *data)
{
	(void)c;
	(void)data;
	if (dbus_message_is_method_call(msg, "org.bluez.Profile1", "NewConnection")) {
		static const char hello[] = "nanopen notifs 1\n";
		const char *dev = "";
		int fd = -1;

		if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_OBJECT_PATH, &dev, DBUS_TYPE_UNIX_FD, &fd,
					   DBUS_TYPE_INVALID) || fd < 0) {
			reply(msg, dbus_message_new_error(msg, "org.bluez.Error.Rejected", "no socket"));
			return DBUS_HANDLER_RESULT_HANDLED;
		}
		hang_up("replaced by a new connection");
		conn = fd;
		from.n = from.skip = 0;
		snprintf(peer, sizeof(peer), "%s", addr_of(dev));
		fprintf(stderr, "btnotif: connected: %s\n", peer);
		set_state(peer);
		if (write(conn, hello, sizeof(hello) - 1) < 0)
			hang_up("closed at once");
		reply(msg, NULL);
		return DBUS_HANDLER_RESULT_HANDLED;
	}
	if (dbus_message_is_method_call(msg, "org.bluez.Profile1", "RequestDisconnection")) {
		hang_up("disconnected");
		reply(msg, NULL);
		return DBUS_HANDLER_RESULT_HANDLED;
	}
	if (dbus_message_is_method_call(msg, "org.bluez.Profile1", "Release")) {
		reply(msg, NULL);
		stop = 1;
		return DBUS_HANDLER_RESULT_HANDLED;
	}
	return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

static int register_profile(void)
{
	const char *path = NOTIF_PATH, *uuid = NOTIF_UUID;
	DBusMessage *m = dbus_message_new_method_call("org.bluez", "/org/bluez",
						      "org.bluez.ProfileManager1", "RegisterProfile");
	DBusMessageIter i, d;

	dbus_message_iter_init_append(m, &i);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_OBJECT_PATH, &path);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &uuid);
	dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
	dict_str(&d, "Name", "NanoPen notifications");
	dict_str(&d, "Role", "server");
	dict_u16(&d, "Channel", NOTIF_CHANNEL);
	dict_bool(&d, "RequireAuthentication", 1);
	dict_bool(&d, "RequireAuthorization", 0);
	dict_bool(&d, "AutoConnect", 0);
	dbus_message_iter_close_container(&i, &d);
	return call("RegisterProfile", m);
}

/*
 * The paired phones: in KEYS_DIR/ADAPTER/DEVICE/info, a link key and a
 * class of device whose major class is 2, phone (a PC or headphones paired
 * too are not called). out: up to max addresses.
 */
static int paired_phones(char out[][18], int max)
{
	DIR *a = opendir(KEYS_DIR), *d;
	struct dirent *ea, *ed;
	int n = 0;

	while (a && n < max && (ea = readdir(a))) {
		char dir[320];

		if (strlen(ea->d_name) != 17 || ea->d_name[2] != ':')
			continue;
		snprintf(dir, sizeof(dir), KEYS_DIR "/%s", ea->d_name);
		if (!(d = opendir(dir)))
			continue;
		while (n < max && (ed = readdir(d))) {
			char info[600], l[1024];
			unsigned long cls = 0;
			int key = 0;
			FILE *f;

			if (strlen(ed->d_name) != 17 || ed->d_name[2] != ':')
				continue;
			snprintf(info, sizeof(info), "%s/%s/info", dir, ed->d_name);
			if (!(f = fopen(info, "r")))
				continue;
			while (fgets(l, sizeof(l), f)) {
				if (!strncmp(l, "[LinkKey]", 9))
					key = 1;
				else if (!strncmp(l, "Class=", 6))
					cls = strtoul(l + 6, NULL, 0);
			}
			fclose(f);
			if (key && ((cls >> 8) & 0x1f) == 2)
				snprintf(out[n++], 18, "%.17s", ed->d_name);
		}
		closedir(d);
	}
	if (a)
		closedir(a);
	return n;
}

/*
 * Calls the phone, once, as Bluetooth comes on: a short link to its SDP
 * service (which needs no key, and shows nothing on the phone). The app
 * hears of it (Android tells it of a link to the chosen iPod) and connects
 * at once, where it would wait for its next try, up to 2 minutes. In a
 * child process: a phone out of reach takes 5 seconds not to answer, and
 * meanwhile the phone may already be calling.
 */
static void call_phone(void)
{
	char ph[CALL_MAX][18];
	const char *w = getenv("NANOPEN_PHONE");
	int n, i;

	if (w && *w) {
		snprintf(ph[0], sizeof(ph[0]), "%s", w);
		n = 1;
	} else {
		n = paired_phones(ph, CALL_MAX);
	}
	if (!n) {
		fprintf(stderr, "btnotif: no paired phone to call (docs/NOTIFS.md, keep the pairing)\n");
		return;
	}
	if (fork() != 0)
		return;
	for (i = 0; i < n; i++) {
		int s = l2_connect(ph[i], 1);

		if (s < 0) {
			fprintf(stderr, "btnotif: called %s: no answer (%s); waiting for it\n",
				ph[i], strerror(errno));
			continue;
		}
		fprintf(stderr, "btnotif: called %s: it answered, its app connects now\n", ph[i]);
		sleep(CALL_HOLD_S);
		close(s);
	}
	_exit(0);
}

int btnotif_main(int argc, char **argv)
{
	static const DBusObjectPathVTable vt = { .message_function = profile };
	int from_input = argc > 1 && !strcmp(argv[1], "-"), input_open = from_input, dfd = -1;
	DBusError e;

	signal(SIGPIPE, SIG_IGN);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);
	screen_open();
	if (!from_input) {
		dbus_error_init(&e);
		bus = dbus_bus_get(DBUS_BUS_SYSTEM, &e);
		if (!bus) {
			fprintf(stderr, "btnotif: no system bus (\"bt on\" first): %s\n", e.message);
			return 1;
		}
		dbus_connection_register_object_path(bus, NOTIF_PATH, &vt, NULL);
		if (register_profile())
			return 1;
		if (set_bool("Connectable", 1))
			fprintf(stderr, "btnotif: the iPod could not be made connectable: "
				"the phone will not reach it\n");
		dbus_connection_get_unix_fd(bus, &dfd);
		set_state(NULL);
		fprintf(stderr, "btnotif: waiting for the phone (RFCOMM channel %d)\n", NOTIF_CHANNEL);
		signal(SIGCHLD, SIG_IGN);	/* call_phone()'s child: nobody waits for it */
		call_phone();
	}
	while (!stop) {
		struct pollfd p[3];
		long wait = 5000;

		/* what libdbus has already read is dispatched first */
		while (bus && dbus_connection_dispatch(bus) == DBUS_DISPATCH_DATA_REMAINS)
			;
		if (banner_until)
			wait = (long)(banner_until - ui_ms()) > 0 ? (long)(banner_until - ui_ms()) : 0;
		p[0] = (struct pollfd){ dfd, POLLIN, 0 };
		p[1] = (struct pollfd){ conn, POLLIN, 0 };
		p[2] = (struct pollfd){ input_open ? 0 : -1, POLLIN, 0 };
		if (poll(p, 3, (int)wait) < 0 && errno != EINTR)
			break;
		if (bus && p[0].revents)
			dbus_connection_read_write(bus, 0);
		if (conn >= 0 && p[1].revents && feed(conn, conn) < 0)
			hang_up("closed the connection");
		if (input_open && p[2].revents && feed(0, 1) < 0)
			input_open = 0;
		if (banner_until && (long)(ui_ms() - banner_until) >= 0)
			banner_end();
		if (bus && !dbus_connection_get_is_connected(bus)) {
			fprintf(stderr, "btnotif: D-Bus went away (Bluetooth off?)\n");
			break;
		}
		if (from_input && !input_open && !banner_until)
			break;
	}
	banner_end();
	if (conn >= 0)
		close(conn);
	if (!from_input)
		unlink(NOTIF_STATE);
	return 0;
}
