// SPDX-License-Identifier: GPL-2.0
/*
 * btmedia: the iPod as a remote for the music playing on a phone, over
 * Bluetooth (AVRCP, the remote control profile). The sound stays on the
 * phone: no A2DP, no bluealsa. The "Musique" tile (perso/apps/musique.c)
 * runs it and draws what it says; it works on its own in a shell too.
 * "bt on" first.
 *
 *   btmedia      the phone: $NANOPEN_PHONE (an address, from .env) if set,
 *                else the first phone paired since start-up, else the
 *                iPod becomes visible ($NANOPEN_BT_VISIBLE seconds, 0: as
 *                long as btmedia runs) and waits for a phone to pair
 *
 * How: bluetoothd does the work. Its AVRCP plugin (built in, see
 * build-userland.sh) announces the iPod as a remote control (AVRCP CT) and,
 * once connected to the phone's AVRCP target, shows the phone's player on
 * D-Bus as org.bluez.MediaPlayer1: Status, Track (Title, Artist, Album,
 * Duration), Position, and the methods Play, Pause, Next, Previous, Press.
 * btmedia
 *   - registers the pairing agent of btserial.c (yes to everything),
 *   - finds the phone (Adapter1.ConnectDevice for an address from .env:
 *     a phone is not visible to a search, but it answers its address),
 *     pairs if needed (the phone asks to confirm), trusts it,
 *   - opens the AVRCP link from the iPod's side (Device1.ConnectProfile
 *     with the AVRCP target UUID: a phone opens it on its own only next
 *     to its audio link, which the iPod does not offer), again every 15 s
 *     while it is down,
 *   - follows bluetoothd's signals for the player and prints them,
 *   - is also a keyboard with media keys only (HID, see "HID" below): the
 *     keys go that way, as Android ignores the AVRCP ones but play.
 *
 * Output, one line each, for the tile (stdout, line-buffered):
 *   state nophone|connecting|pairing|linked|failed
 *   info TEXT            why the last step failed (bluetoothd's words)
 *   phone ADDRESS NAME   the phone it works with
 *   newphone ADDRESS     a phone that has just paired (for .env)
 *   visible SECONDS      the iPod can be found (0: while btmedia runs)
 *   player NAME          the phone's app (Spotify, ...), if it says
 *   status playing|paused|stopped|forward-seek|reverse-seek|error
 *   track                a new track: title, artist, album, duration follow
 *   title TEXT / artist TEXT / album TEXT / duration MS
 *   position MS          as of now (the phone sends it on changes only)
 *   hid on|off|none      the media keys: open, closed, impossible
 * Input, one command a line (stdin):
 *   play  pause  toggle  next  prev  volup  voldown  quit
 * Diagnostics go to stderr.
 *
 * Memory: no new library. btmedia is a name of the btserial program
 * (symlink), which already holds libdbus.
 */
#include "btdbus.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define AVRCP_TG_UUID	"0000110c-0000-1000-8000-00805f9b34fb"
#define RETRY_MS	15000
#define CALL_MS		30000	/* Pair waits for the phone's user */

/* AV/C passthrough keys for MediaPlayer1.Press */
#define AVC_VOLUME_UP	0x41
#define AVC_VOLUME_DOWN	0x42

static char want[18];		/* $NANOPEN_PHONE, upper case */
static char dev[64];		/* the phone's object path, or "" */
static char devname[64];
static char player[128];	/* its MediaPlayer1, or "" while not linked */
static char status[16] = "stopped";
static int paired, busy, visible;
static unsigned long next_try;
static int hid_up, hid_tries;	/* HID (below): both channels open; tries this link */
static unsigned long hid_next;
static volatile sig_atomic_t stop;

static void on_signal(int s)
{
	(void)s;
	stop = 1;
}

static unsigned long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long)t.tv_sec * 1000ul + (unsigned long)t.tv_nsec / 1000000ul;
}

/* one line for the tile; text cut at the line end, never more than one line */
static void out(const char *key, const char *val)
{
	if (!val) {
		printf("%s\n", key);
		return;
	}
	printf("%s %.*s\n", key, (int)strcspn(val, "\r\n"), val);
}

static void out_u(const char *key, unsigned long v)
{
	printf("%s %lu\n", key, v);
}

static const char *state;
static void set_state(const char *s)
{
	if (state != s)
		out("state", s);
	state = s;
}

static void devpath(const char *addr, char *p, size_t n)
{
	snprintf(p, n, ADAPTER "/dev_%c%c_%c%c_%c%c_%c%c_%c%c_%c%c", addr[0], addr[1], addr[3],
		 addr[4], addr[6], addr[7], addr[9], addr[10], addr[12], addr[13], addr[15], addr[16]);
}

/* ---- reading what bluetoothd sends ---- */

/* the value of a variant as a string (s or o) or a number (u, q, y, b) */
static const char *var_str(DBusMessageIter *v)
{
	const char *s = NULL;
	int t = dbus_message_iter_get_arg_type(v);

	if (t == DBUS_TYPE_STRING || t == DBUS_TYPE_OBJECT_PATH)
		dbus_message_iter_get_basic(v, &s);
	return s;
}

static int var_num(DBusMessageIter *v, unsigned long *n)
{
	int t = dbus_message_iter_get_arg_type(v);
	dbus_uint32_t u = 0;
	dbus_uint16_t q = 0;
	unsigned char y = 0;
	dbus_bool_t b = 0;

	switch (t) {
	case DBUS_TYPE_UINT32: dbus_message_iter_get_basic(v, &u); *n = u; return 0;
	case DBUS_TYPE_UINT16: dbus_message_iter_get_basic(v, &q); *n = q; return 0;
	case DBUS_TYPE_BYTE: dbus_message_iter_get_basic(v, &y); *n = y; return 0;
	case DBUS_TYPE_BOOLEAN: dbus_message_iter_get_basic(v, &b); *n = b; return 0;
	}
	return -1;
}

/* calls fn(key, value) for each entry of an a{sv} that i points at */
typedef void (*prop_fn)(const char *path, const char *key, DBusMessageIter *val);
static void each_prop(const char *path, DBusMessageIter *i, prop_fn fn)
{
	DBusMessageIter a, e, v;

	if (dbus_message_iter_get_arg_type(i) != DBUS_TYPE_ARRAY)
		return;
	dbus_message_iter_recurse(i, &a);
	while (dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_DICT_ENTRY) {
		const char *k = NULL;

		dbus_message_iter_recurse(&a, &e);
		dbus_message_iter_get_basic(&e, &k);
		dbus_message_iter_next(&e);
		dbus_message_iter_recurse(&e, &v);
		if (k)
			fn(path, k, &v);
		dbus_message_iter_next(&a);
	}
}

static void track_prop(const char *path, const char *k, DBusMessageIter *v)
{
	unsigned long n;

	(void)path;
	if (!strcmp(k, "Title") || !strcmp(k, "Artist") || !strcmp(k, "Album")) {
		const char *s = var_str(v);
		char key[8];

		snprintf(key, sizeof(key), "%c%s", k[0] + 32, k + 1);
		out(key, s ? s : "");
	} else if (!strcmp(k, "Duration") && !var_num(v, &n)) {
		out_u("duration", n);
	}
}

static void player_prop(const char *path, const char *k, DBusMessageIter *v)
{
	unsigned long n;
	const char *s;

	(void)path;
	if (!strcmp(k, "Status") && (s = var_str(v))) {
		snprintf(status, sizeof(status), "%s", s);
		out("status", s);
	} else if (!strcmp(k, "Position") && !var_num(v, &n)) {
		out_u("position", n);
	} else if (!strcmp(k, "Name") && (s = var_str(v))) {
		out("player", s);
	} else if (!strcmp(k, "Track")) {
		/* a whole new Track each time: what it leaves out is empty */
		out("track", NULL);
		out("title", "");
		out("artist", "");
		out("album", "");
		out_u("duration", 0);
		each_prop(path, v, track_prop);
	}
}

static void adopt(const char *path, const char *name);

static int dev_paired_now;
static void device_prop(const char *path, const char *k, DBusMessageIter *v)
{
	unsigned long n;
	const char *s;

	if ((!strcmp(k, "Alias") || !strcmp(k, "Name")) && (s = var_str(v))) {
		if (!strcmp(path, dev) && strcmp(devname, s)) {
			snprintf(devname, sizeof(devname), "%s", s);
			printf("phone %s %s\n", addr_of(dev), devname);
		}
	} else if (!strcmp(k, "Paired") && !var_num(v, &n)) {
		dev_paired_now = (int)n;
		if (!strcmp(path, dev))
			paired = (int)n;
	}
}

/* 1: a device's path (ADAPTER/dev_XX_..), 2: an object under one, 0: other */
#define DEV_LEN (sizeof(ADAPTER) - 1 + 5 + 17)
static int dev_level(const char *o)
{
	if (strncmp(o, ADAPTER "/dev_", sizeof(ADAPTER) + 4) || strlen(o) < DEV_LEN)
		return 0;
	return o[DEV_LEN] ? 2 : 1;
}

static int is_dev_of(const char *path, const char *d)
{
	size_t n = strlen(d);

	return n && !strncmp(path, d, n) && path[n] == '/';
}

/* a device's properties; a phone that pairs while none is chosen is taken */
static void device_props(const char *path, DBusMessageIter *props, int from_change)
{
	char w[64];

	dev_paired_now = -1;
	each_prop(path, props, device_prop);
	if (dev[0])
		return;
	if (want[0]) {			/* the phone of .env, known to bluetoothd */
		devpath(want, w, sizeof(w));
		if (!strcmp(path, w)) {
			adopt(path, want);
			paired = dev_paired_now == 1;
		}
	} else if (dev_paired_now == 1) {	/* a phone that pairs */
		adopt(path, "");
		if (from_change)
			out("newphone", addr_of(path));
	}
	if (dev[0])
		each_prop(path, props, device_prop);	/* its name, now that it is ours */
}

static void player_found(const char *path, DBusMessageIter *props)
{
	if (dev_level(path) != 2)
		return;
	if (!dev[0] && !want[0])
		adopt(path, "");	/* the phone opened the link itself */
	if (!is_dev_of(path, dev))
		return;
	if (strcmp(player, path)) {
		snprintf(player, sizeof(player), "%s", path);
		fprintf(stderr, "btmedia: player %s\n", path);
		hid_tries = 0;		/* a new link: the iPod may open HID again */
		hid_next = now_ms() + 3000;	/* after pairing, the phone opens it */
	}
	set_state("linked");
	if (props)
		each_prop(path, props, player_prop);
}

static void player_gone(const char *path)
{
	if (strcmp(path, player))
		return;
	player[0] = 0;
	out("status", "stopped");
	set_state("connecting");
	next_try = now_ms() + 2000;
}

/* the interfaces of one object: a{sa{sv}} */
static void interfaces(const char *path, DBusMessageIter *i)
{
	DBusMessageIter a, e;

	if (dbus_message_iter_get_arg_type(i) != DBUS_TYPE_ARRAY)
		return;
	dbus_message_iter_recurse(i, &a);
	while (dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_DICT_ENTRY) {
		const char *iface = NULL;

		dbus_message_iter_recurse(&a, &e);
		dbus_message_iter_get_basic(&e, &iface);
		dbus_message_iter_next(&e);
		if (iface && !strcmp(iface, "org.bluez.Device1"))
			device_props(path, &e, 0);
		else if (iface && !strcmp(iface, "org.bluez.MediaPlayer1"))
			player_found(path, &e);
		dbus_message_iter_next(&a);
	}
}

static DBusHandlerResult on_message(DBusConnection *c, DBusMessage *m, void *data)
{
	const char *path = dbus_message_get_path(m), *iface = NULL, *obj = NULL;
	DBusMessageIter i;

	(void)c;
	(void)data;
	if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_SIGNAL || !path)
		return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
	if (dbus_message_is_signal(m, "org.freedesktop.DBus.Properties", "PropertiesChanged")) {
		if (!dbus_message_iter_init(m, &i))
			return DBUS_HANDLER_RESULT_HANDLED;
		dbus_message_iter_get_basic(&i, &iface);
		dbus_message_iter_next(&i);
		if (!strcmp(iface, "org.bluez.Device1"))
			device_props(path, &i, 1);
		else if (!strcmp(iface, "org.bluez.MediaPlayer1")) {
			if (!player[0] || strcmp(path, player))
				player_found(path, NULL);
			if (!strcmp(path, player))
				each_prop(path, &i, player_prop);
		}
	} else if (dbus_message_is_signal(m, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded")) {
		if (!dbus_message_iter_init(m, &i))
			return DBUS_HANDLER_RESULT_HANDLED;
		dbus_message_iter_get_basic(&i, &obj);
		dbus_message_iter_next(&i);
		interfaces(obj, &i);
	} else if (dbus_message_is_signal(m, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved")) {
		DBusMessageIter a;

		if (!dbus_message_iter_init(m, &i))
			return DBUS_HANDLER_RESULT_HANDLED;
		dbus_message_iter_get_basic(&i, &obj);
		dbus_message_iter_next(&i);
		if (dbus_message_iter_get_arg_type(&i) != DBUS_TYPE_ARRAY)
			return DBUS_HANDLER_RESULT_HANDLED;
		for (dbus_message_iter_recurse(&i, &a); dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_STRING;
		     dbus_message_iter_next(&a)) {
			dbus_message_iter_get_basic(&a, &iface);
			if (!strcmp(iface, "org.bluez.MediaPlayer1"))
				player_gone(obj);
			if (!strcmp(iface, "org.bluez.Device1") && !strcmp(obj, dev)) {
				paired = 0;	/* removed on the iPod: pair again */
				player_gone(player);
			}
		}
	}
	return DBUS_HANDLER_RESULT_HANDLED;
}

/* every object bluetoothd has, once at start */
static void scan_objects(void)
{
	DBusMessage *m = dbus_message_new_method_call("org.bluez", "/",
						      "org.freedesktop.DBus.ObjectManager",
						      "GetManagedObjects"), *r;
	DBusMessageIter i, a, e;
	DBusError err;

	dbus_error_init(&err);
	r = dbus_connection_send_with_reply_and_block(bus, m, 10000, &err);
	dbus_message_unref(m);
	if (!r) {
		fprintf(stderr, "btmedia: GetManagedObjects: %s\n", err.message);
		dbus_error_free(&err);
		return;
	}
	if (dbus_message_iter_init(r, &i) && dbus_message_iter_get_arg_type(&i) == DBUS_TYPE_ARRAY) {
		/* devices first, so that a player finds its phone chosen */
		for (int pass = 0; pass < 2; pass++) {
			for (dbus_message_iter_recurse(&i, &a);
			     dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_DICT_ENTRY;
			     dbus_message_iter_next(&a)) {
				const char *obj = NULL;

				dbus_message_iter_recurse(&a, &e);
				dbus_message_iter_get_basic(&e, &obj);
				dbus_message_iter_next(&e);
				if (dev_level(obj) == pass + 1)
					interfaces(obj, &e);	/* dev_X, then its player */
			}
		}
	}
	dbus_message_unref(r);
}

/* ---- the steps towards the link ---- */

static void adopt(const char *path, const char *name)
{
	char p[64];

	if (!dev_level(path))
		return;
	snprintf(p, sizeof(p), "%.*s", (int)DEV_LEN, path);
	if (!strcmp(p, dev))
		return;
	snprintf(dev, sizeof(dev), "%s", p);
	snprintf(devname, sizeof(devname), "%s", name);
	paired = 0;
	if (!*name) {		/* its name, when the signal had none */
		const char *i = "org.bluez.Device1", *k = "Alias", *s;
		DBusMessage *m = dbus_message_new_method_call("org.bluez", dev,
							      "org.freedesktop.DBus.Properties", "Get"), *r;
		DBusMessageIter it, v;

		dbus_message_append_args(m, DBUS_TYPE_STRING, &i, DBUS_TYPE_STRING, &k, DBUS_TYPE_INVALID);
		r = dbus_connection_send_with_reply_and_block(bus, m, 3000, NULL);
		dbus_message_unref(m);
		if (r && dbus_message_iter_init(r, &it) &&
		    dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT) {
			dbus_message_iter_recurse(&it, &v);
			if ((s = var_str(&v)))
				snprintf(devname, sizeof(devname), "%s", s);
		}
		if (r)
			dbus_message_unref(r);
	}
	printf("phone %s %s\n", addr_of(dev), devname);
	fprintf(stderr, "btmedia: phone %s\n", dev);
	next_try = 0;
}

typedef void (*done_fn)(DBusMessage *r, const char *err);
static void ignore_done(DBusMessage *r, const char *err);

static void notify(DBusPendingCall *pc, void *data)
{
	DBusMessage *r = dbus_pending_call_steal_reply(pc);
	done_fn done = (done_fn)data;
	const char *err = NULL;

	if (done != ignore_done)
		busy = 0;		/* a step of tick() has its answer */
	if (r && dbus_message_get_type(r) == DBUS_MESSAGE_TYPE_ERROR) {
		if (!dbus_message_get_args(r, NULL, DBUS_TYPE_STRING, &err, DBUS_TYPE_INVALID))
			err = dbus_message_get_error_name(r);
		if (!err)
			err = "error";
	}
	if (!r)
		err = "no answer";
	if (done)
		done(r, err);
	if (r)
		dbus_message_unref(r);
	dbus_pending_call_unref(pc);
}

/* sends m without waiting; done(reply, error or NULL) runs later */
static void async(DBusMessage *m, done_fn done, int chain)
{
	DBusPendingCall *pc = NULL;

	if (m && dbus_connection_send_with_reply(bus, m, &pc, CALL_MS) && pc) {
		if (chain)
			busy = 1;
		dbus_pending_call_set_notify(pc, notify, (void *)done, NULL);
	}
	if (m)
		dbus_message_unref(m);
}

static void failed(const char *what, const char *err)
{
	fprintf(stderr, "btmedia: %s: %s\n", what, err);
	out("info", err);
	set_state("failed");
	next_try = now_ms() + RETRY_MS;
}

static void found_done(DBusMessage *r, const char *err)
{
	(void)r;
	/* AlreadyExists: bluetoothd knew it, fine too */
	if (err && !strstr(err, "xist")) {
		failed("ConnectDevice", err);
		return;
	}
	if (!dev[0]) {		/* else its InterfacesAdded came first */
		devpath(want, dev, sizeof(dev));
		printf("phone %s %s\n", want, devname);
	}
	next_try = 0;
}

static void pair_done(DBusMessage *r, const char *err)
{
	(void)r;
	if (err && !strstr(err, "xist")) {
		failed("Pair", err);
		return;
	}
	paired = 1;
	next_try = 0;
}

static void link_done(DBusMessage *r, const char *err)
{
	(void)r;
	if (err && !strstr(err, "lready")) {
		failed("ConnectProfile", err);
		return;
	}
	/* the player shows up by itself; if not, try again later */
	next_try = now_ms() + RETRY_MS;
}

static void ignore_done(DBusMessage *r, const char *err)
{
	(void)r;
	if (err)
		fprintf(stderr, "btmedia: %s\n", err);
}

static void set_trusted(void)
{
	const char *iface = "org.bluez.Device1", *prop = "Trusted";
	dbus_bool_t yes = 1;
	DBusMessage *m = dbus_message_new_method_call("org.bluez", dev,
						      "org.freedesktop.DBus.Properties", "Set");
	DBusMessageIter i, v;

	dbus_message_iter_init_append(m, &i);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &iface);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &prop);
	dbus_message_iter_open_container(&i, DBUS_TYPE_VARIANT, "b", &v);
	dbus_message_iter_append_basic(&v, DBUS_TYPE_BOOLEAN, &yes);
	dbus_message_iter_close_container(&i, &v);
	async(m, ignore_done, 0);
}

static void make_visible(void)
{
	const char *vis = getenv("NANOPEN_BT_VISIBLE");
	unsigned secs = vis && *vis ? (unsigned)strtoul(vis, NULL, 10) : 180;

	if (visible)
		return;
	visible = 1;
	set_bool("Pairable", 1);
	set_u32("DiscoverableTimeout", secs);
	if (set_bool("Discoverable", 1))
		out("info", "the iPod could not be made visible");
	out_u("visible", secs);
}

/* the next step, when nothing is under way */
static void tick(void)
{
	DBusMessage *m;

	if (busy || player[0] || now_ms() < next_try)
		return;
	if (!dev[0]) {
		if (!want[0]) {
			set_state("nophone");
			make_visible();
			next_try = now_ms() + 1000;
			return;
		}
		/* a phone is not visible to a search, but it answers its address */
		DBusMessageIter i, d, e, v;
		const char *k = "Address", *a = want;

		set_state("connecting");
		m = dbus_message_new_method_call("org.bluez", ADAPTER, "org.bluez.Adapter1",
						 "ConnectDevice");
		dbus_message_iter_init_append(m, &i);
		dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
		dbus_message_iter_open_container(&d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
		dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &k);
		dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "s", &v);
		dbus_message_iter_append_basic(&v, DBUS_TYPE_STRING, &a);
		dbus_message_iter_close_container(&e, &v);
		dbus_message_iter_close_container(&d, &e);
		dbus_message_iter_close_container(&i, &d);
		async(m, found_done, 1);
		return;
	}
	if (visible) {
		set_bool("Discoverable", 0);
		visible = 0;
	}
	if (!paired) {
		set_state("pairing");
		async(dbus_message_new_method_call("org.bluez", dev, "org.bluez.Device1", "Pair"),
		      pair_done, 1);
		return;
	}
	set_trusted();
	set_state("connecting");
	m = dbus_message_new_method_call("org.bluez", dev, "org.bluez.Device1", "ConnectProfile");
	{
		const char *u = AVRCP_TG_UUID;

		dbus_message_append_args(m, DBUS_TYPE_STRING, &u, DBUS_TYPE_INVALID);
	}
	async(m, link_done, 1);
}

/* ---- HID: the media keys of a Bluetooth keyboard ----
 *
 * Android drops the AVRCP keys (pause, next, previous, volume) of a device
 * that is not its active audio device: only play gets through (its AVRCP
 * target, device.cc, HandlePassThrough). The iPod has no audio link, so it
 * is also a keyboard with media keys only (HID, Consumer Control), and
 * Android gives those keys to the app that plays, audio link or not.
 * AVRCP still brings the title, the artist and the position.
 *
 * bluetoothd announces the HID service: the SDP record below, through
 * RegisterProfile with no channel of its own (its HID plugin is not built,
 * see build-userland.sh). btmedia waits on the two HID channels itself,
 * control (PSM 0x11) and interrupt (0x13). The phone opens them when it
 * pairs from its Bluetooth settings (it connects every service it finds);
 * later the iPod opens them itself once AVRCP is up (HIDReconnectInitiate),
 * which works once the phone knows the iPod as a keyboard. A key is input
 * report 1 with its bit set, then with every bit clear. Media keys only do
 * not make an "alphabetic" keyboard for Android: the phone keeps its
 * on-screen keyboard.
 */
#define HID_UUID	"00001124-0000-1000-8000-00805f9b34fb"
#define HID_PATH	"/nanopen/hid"
#define PSM_HID_CTRL	0x11
#define PSM_HID_INTR	0x13
#define HID_TRIES	3	/* the iPod opens HID at most this many times a link */
#define BTPROTO_L2CAP	0
#define SOL_BLUETOOTH	274
#define BT_SECURITY	4
#define BT_SECURITY_MEDIUM 2

struct sockaddr_l2 {
	sa_family_t l2_family;
	unsigned short l2_psm;		/* little-endian, as the CPU */
	unsigned char l2_bdaddr[6];	/* last byte of the written address first */
	unsigned short l2_cid;
	unsigned char l2_bdaddr_type;
};

/* the bits of input report 1, in the order of the descriptor's usages */
enum { K_PLAYPAUSE = 1, K_NEXT = 2, K_PREV = 4, K_VOLUP = 8, K_VOLDOWN = 16, K_MUTE = 32,
       K_PLAY = 64, K_PAUSE = 128 };

/* Usage Page Consumer, Usage Consumer Control, Collection Application,
 * Report ID 1, 8 one-bit buttons: Play/Pause (cd), Next (b5), Previous
 * (b6), Volume + (e9), Volume - (ea), Mute (e2), Play (b0), Pause (b1) */
#define HID_DESC "050c0901a1018501150025017501950809cd09b509b609e909ea09e209b009b18102c0"

static const char hid_record[] =
	"<?xml version=\"1.0\" encoding=\"UTF-8\" ?><record>"
	"<attribute id=\"0x0001\"><sequence><uuid value=\"0x1124\"/></sequence></attribute>"
	"<attribute id=\"0x0004\"><sequence>"
	"<sequence><uuid value=\"0x0100\"/><uint16 value=\"0x0011\"/></sequence>"
	"<sequence><uuid value=\"0x0011\"/></sequence></sequence></attribute>"
	"<attribute id=\"0x0005\"><sequence><uuid value=\"0x1002\"/></sequence></attribute>"
	"<attribute id=\"0x0006\"><sequence><uint16 value=\"0x656e\"/><uint16 value=\"0x006a\"/>"
	"<uint16 value=\"0x0100\"/></sequence></attribute>"
	"<attribute id=\"0x0009\"><sequence><sequence><uuid value=\"0x1124\"/>"
	"<uint16 value=\"0x0101\"/></sequence></sequence></attribute>"
	"<attribute id=\"0x000d\"><sequence><sequence>"
	"<sequence><uuid value=\"0x0100\"/><uint16 value=\"0x0013\"/></sequence>"
	"<sequence><uuid value=\"0x0011\"/></sequence></sequence></sequence></attribute>"
	"<attribute id=\"0x0100\"><text value=\"NanoPen\"/></attribute>"
	"<attribute id=\"0x0101\"><text value=\"Touches multimedia\"/></attribute>"
	"<attribute id=\"0x0102\"><text value=\"NanoPen\"/></attribute>"
	"<attribute id=\"0x0201\"><uint16 value=\"0x0111\"/></attribute>"
	"<attribute id=\"0x0202\"><uint8 value=\"0x00\"/></attribute>"
	"<attribute id=\"0x0203\"><uint8 value=\"0x00\"/></attribute>"
	"<attribute id=\"0x0204\"><boolean value=\"true\"/></attribute>"
	"<attribute id=\"0x0205\"><boolean value=\"true\"/></attribute>"
	"<attribute id=\"0x0206\"><sequence><sequence><uint8 value=\"0x22\"/>"
	"<text encoding=\"hex\" value=\"" HID_DESC "\"/></sequence></sequence></attribute>"
	"<attribute id=\"0x0207\"><sequence><sequence><uint16 value=\"0x0409\"/>"
	"<uint16 value=\"0x0100\"/></sequence></sequence></attribute>"
	"<attribute id=\"0x020c\"><uint16 value=\"0x0c80\"/></attribute>"
	"<attribute id=\"0x020d\"><boolean value=\"false\"/></attribute>"
	"<attribute id=\"0x020e\"><boolean value=\"false\"/></attribute>"
	"</record>";

static int hid_lctl = -1, hid_lint = -1;	/* waiting for the phone */
static int hid_ctl = -1, hid_int = -1;		/* the two channels, or -1 */
/* Profile1 on HID_PATH: bluetoothd hands it nothing (no channel of its own) */
static DBusHandlerResult hid_profile(DBusConnection *c, DBusMessage *msg, void *data)
{
	(void)c;
	(void)data;
	if (dbus_message_get_type(msg) != DBUS_MESSAGE_TYPE_METHOD_CALL)
		return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
	reply(msg, NULL);
	return DBUS_HANDLER_RESULT_HANDLED;
}

static int hid_register(void)
{
	const char *path = HID_PATH, *uuid = HID_UUID;
	DBusMessage *m = dbus_message_new_method_call("org.bluez", "/org/bluez",
						      "org.bluez.ProfileManager1", "RegisterProfile");
	DBusMessageIter i, d;

	dbus_message_iter_init_append(m, &i);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_OBJECT_PATH, &path);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &uuid);
	dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
	dict_str(&d, "Name", "NanoPen keys");
	dict_str(&d, "Role", "server");
	dict_str(&d, "ServiceRecord", hid_record);
	dict_bool(&d, "RequireAuthentication", 0);
	dict_bool(&d, "RequireAuthorization", 0);
	dbus_message_iter_close_container(&i, &d);
	return call("RegisterProfile (HID)", m);
}

static int hid_listen(unsigned psm)
{
	struct sockaddr_l2 a = { .l2_family = AF_BLUETOOTH, .l2_psm = (unsigned short)psm };
	int s = socket(AF_BLUETOOTH, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, BTPROTO_L2CAP);

	if (s >= 0 && (bind(s, (struct sockaddr *)&a, sizeof(a)) || listen(s, 1))) {
		close(s);
		s = -1;
	}
	if (s < 0)
		fprintf(stderr, "btmedia: HID PSM 0x%02x: %s\n", psm, strerror(errno));
	return s;
}

/* the iPod opens a HID channel to the phone; waits 5 s at most */
static int hid_dial(unsigned psm)
{
	struct sockaddr_l2 a = { .l2_family = AF_BLUETOOTH };
	struct { unsigned char level, key_size; } sec = { BT_SECURITY_MEDIUM, 0 };
	struct pollfd p = { .events = POLLOUT };
	unsigned b[6];
	int s, e = 0;
	socklen_t n = sizeof(e);

	if (sscanf(addr_of(dev), "%x:%x:%x:%x:%x:%x", &b[5], &b[4], &b[3], &b[2], &b[1], &b[0]) != 6)
		return -1;
	s = socket(AF_BLUETOOTH, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, BTPROTO_L2CAP);
	if (s < 0)
		return -1;
	setsockopt(s, SOL_BLUETOOTH, BT_SECURITY, &sec, sizeof(sec));
	if (bind(s, (struct sockaddr *)&a, sizeof(a)) == 0) {
		for (int i = 0; i < 6; i++)
			a.l2_bdaddr[i] = (unsigned char)b[i];
		a.l2_psm = (unsigned short)psm;
		if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0)
			return s;
		if (errno == EINPROGRESS) {
			p.fd = s;
			if (poll(&p, 1, 5000) == 1 && !getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &n) && !e)
				return s;
			errno = e ? e : ETIMEDOUT;
		}
	}
	e = errno;
	close(s);
	errno = e;
	return -1;
}

static void hid_close(const char *why)
{
	if (hid_ctl >= 0)
		close(hid_ctl);
	if (hid_int >= 0)
		close(hid_int);
	hid_ctl = hid_int = -1;
	if (hid_up) {
		fprintf(stderr, "btmedia: HID closed: %s\n", why);
		out("hid", "off");
	}
	hid_up = 0;
	hid_next = now_ms() + 2000;
}

static void hid_check_up(void)
{
	if (hid_up || hid_ctl < 0 || hid_int < 0)
		return;
	hid_up = 1;
	fprintf(stderr, "btmedia: HID open\n");
	out("hid", "on");
}

/* a channel the phone opens: the first one of each kind is kept */
static void hid_accept(int l, int *fd)
{
	int c = accept4(l, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);

	if (c < 0)
		return;
	if (*fd >= 0) {
		close(c);
		return;
	}
	*fd = c;
	hid_check_up();
}

/* what the phone asks on the control channel (HIDP: type in the high nibble) */
static void hid_control(void)
{
	unsigned char b[64], r[3];
	ssize_t n = recv(hid_ctl, b, sizeof(b), MSG_DONTWAIT);
	size_t len = 1;

	if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
		hid_close("the phone closed the control channel");
		return;
	}
	if (n < 1)
		return;
	switch (b[0] >> 4) {
	case 0x1:			/* HID_CONTROL: unplug is the end */
		if ((b[0] & 0x0f) == 0x05)
			hid_close("unplugged by the phone");
		return;
	case 0x4:			/* GET_REPORT: input report 1, no key down */
		if ((b[0] & 0x03) == 1) {
			r[0] = 0xa1, r[1] = 0x01, r[2] = 0;
			len = 3;
		} else {
			r[0] = 0x02;	/* HANDSHAKE: invalid report ID */
		}
		break;
	case 0x6:			/* GET_PROTOCOL: report mode */
		r[0] = 0xa0, r[1] = 0x01;
		len = 2;
		break;
	case 0x8:			/* GET_IDLE: 0 */
		r[0] = 0xa0, r[1] = 0x00;
		len = 2;
		break;
	case 0x5: case 0x7: case 0x9:	/* SET_REPORT, SET_PROTOCOL, SET_IDLE */
		r[0] = 0x00;		/* HANDSHAKE: successful */
		break;
	default:
		r[0] = 0x03;		/* HANDSHAKE: unsupported request */
	}
	send(hid_ctl, r, len, MSG_NOSIGNAL | MSG_DONTWAIT);
}

/* the interrupt channel: the phone sends nothing we use; a close ends HID */
static void hid_interrupt(void)
{
	unsigned char b[64];
	ssize_t n = recv(hid_int, b, sizeof(b), MSG_DONTWAIT);

	if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR))
		hid_close("the phone closed the interrupt channel");
}

/* a key: down, then up; 0, or -1 when HID is not open */
static int hid_key(unsigned char bits)
{
	unsigned char r[3] = { 0xa1, 0x01, bits };

	if (!hid_up || send(hid_int, r, 3, MSG_NOSIGNAL) != 3)
		return -1;
	r[2] = 0;
	send(hid_int, r, 3, MSG_NOSIGNAL);
	return 0;
}

/* once AVRCP is up: the iPod opens HID if the phone did not */
static void hid_tick(void)
{
	if (hid_up || !player[0] || !dev[0] || hid_tries >= HID_TRIES || now_ms() < hid_next ||
	    hid_lctl < 0)
		return;
	hid_tries++;
	if (hid_ctl < 0 && (hid_ctl = hid_dial(PSM_HID_CTRL)) < 0) {
		fprintf(stderr, "btmedia: HID to the phone (%d/%d): %s\n", hid_tries, HID_TRIES,
			strerror(errno));
		hid_next = now_ms() + RETRY_MS;
		return;
	}
	if (hid_int < 0 && (hid_int = hid_dial(PSM_HID_INTR)) < 0) {
		fprintf(stderr, "btmedia: HID interrupt channel: %s\n", strerror(errno));
		hid_close("no interrupt channel");
		hid_next = now_ms() + RETRY_MS;
		return;
	}
	hid_check_up();
}

/* ---- commands from the tile ---- */

static void command(const char *c)
{
	const char *method = NULL;
	unsigned char key = 0, hk;
	DBusMessage *m;

	if (!strcmp(c, "quit")) {
		stop = 1;
		return;
	}
	/* HID first: Android takes these keys from the iPod, AVRCP ones not */
	hk = !strcmp(c, "toggle") ? K_PLAYPAUSE : !strcmp(c, "play") ? K_PLAY :
	     !strcmp(c, "pause") ? K_PAUSE : !strcmp(c, "next") ? K_NEXT :
	     !strcmp(c, "prev") ? K_PREV : !strcmp(c, "volup") ? K_VOLUP :
	     !strcmp(c, "voldown") ? K_VOLDOWN : 0;
	if (hk && !hid_key(hk))
		return;
	if (!strcmp(c, "toggle"))
		c = !strcmp(status, "playing") ? "pause" : "play";
	if (!strcmp(c, "play"))
		method = "Play";
	else if (!strcmp(c, "pause"))
		method = "Pause";
	else if (!strcmp(c, "next"))
		method = "Next";
	else if (!strcmp(c, "prev"))
		method = "Previous";
	else if (!strcmp(c, "volup"))
		key = AVC_VOLUME_UP;
	else if (!strcmp(c, "voldown"))
		key = AVC_VOLUME_DOWN;
	else {
		fprintf(stderr, "btmedia: unknown command: %s\n", c);
		return;
	}
	if (!player[0]) {
		fprintf(stderr, "btmedia: %s: no phone linked\n", c);
		return;
	}
	m = dbus_message_new_method_call("org.bluez", player, "org.bluez.MediaPlayer1",
					 key ? "Press" : method);
	if (key)
		dbus_message_append_args(m, DBUS_TYPE_BYTE, &key, DBUS_TYPE_INVALID);
	async(m, ignore_done, 0);
}

static void read_commands(int *open_)
{
	static char buf[256];
	static size_t len;
	ssize_t n = read(0, buf + len, sizeof(buf) - 1 - len);
	char *nl;

	if (n <= 0) {
		*open_ = 0;	/* the tile went away */
		stop = 1;
		return;
	}
	buf[len += n] = 0;
	while ((nl = strchr(buf, '\n'))) {
		*nl = 0;
		if (nl > buf && nl[-1] == '\r')
			nl[-1] = 0;
		if (*buf)
			command(buf);
		len -= nl + 1 - buf;
		memmove(buf, nl + 1, len + 1);
	}
	if (len == sizeof(buf) - 1)
		len = 0;
}

int btmedia_main(int argc, char **argv)
{
	static const DBusObjectPathVTable agent_vt = { .message_function = agent };
	static const DBusObjectPathVTable hid_vt = { .message_function = hid_profile };
	const char *w = getenv("NANOPEN_PHONE");
	int input_open = 1, dfd = -1;
	DBusError e;

	(void)argc;
	(void)argv;
	setvbuf(stdout, NULL, _IOLBF, 0);
	signal(SIGPIPE, SIG_IGN);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);
	if (w && strlen(w) == 17) {
		for (int i = 0; i < 17; i++)
			want[i] = w[i] >= 'a' && w[i] <= 'f' ? w[i] - 32 : w[i];
		snprintf(devname, sizeof(devname), "%s", want);
	}

	dbus_error_init(&e);
	bus = dbus_bus_get(DBUS_BUS_SYSTEM, &e);
	if (!bus) {
		fprintf(stderr, "btmedia: no system bus (\"bt on\" first): %s\n", e.message);
		out("info", "no Bluetooth (bt on)");
		return 1;
	}
	dbus_bus_add_match(bus, "type='signal',sender='org.bluez',"
			   "interface='org.freedesktop.DBus.Properties',member='PropertiesChanged'", NULL);
	dbus_bus_add_match(bus, "type='signal',sender='org.bluez',"
			   "interface='org.freedesktop.DBus.ObjectManager'", NULL);
	dbus_connection_add_filter(bus, on_message, NULL, NULL);
	dbus_connection_register_object_path(bus, AGENT_PATH, &agent_vt, NULL);
	if (register_agent())
		out("info", "no pairing agent (another tile has it?)");
	/* the media keys (HID): announced before a phone pairs, so it sees them */
	dbus_connection_register_object_path(bus, HID_PATH, &hid_vt, NULL);
	hid_lctl = hid_listen(PSM_HID_CTRL);
	hid_lint = hid_listen(PSM_HID_INTR);
	if (hid_lctl < 0 || hid_lint < 0 || hid_register()) {
		fprintf(stderr, "btmedia: no HID: pause, next, previous may not work\n");
		out("hid", "none");
	} else {
		out("hid", "off");
	}
	scan_objects();		/* phones paired since start-up, a player */
	dbus_connection_get_unix_fd(bus, &dfd);

	while (!stop) {
		struct pollfd p[6] = {
			{ .fd = dfd, .events = POLLIN },
			{ .fd = input_open ? 0 : -1, .events = POLLIN },
			{ .fd = hid_lctl, .events = POLLIN },
			{ .fd = hid_lint, .events = POLLIN },
			{ .fd = hid_ctl, .events = POLLIN },
			{ .fd = hid_int, .events = POLLIN },
		};

		while (dbus_connection_dispatch(bus) == DBUS_DISPATCH_DATA_REMAINS)
			;
		tick();
		hid_tick();
		dbus_connection_flush(bus);
		if (poll(p, 6, 500) < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		if (p[0].revents)
			dbus_connection_read_write(bus, 0);
		if (input_open && p[1].revents)
			read_commands(&input_open);
		if (p[2].revents)
			hid_accept(hid_lctl, &hid_ctl);
		if (p[3].revents)
			hid_accept(hid_lint, &hid_int);
		if (p[4].revents && hid_ctl >= 0)
			hid_control();
		if (p[5].revents && hid_int >= 0)
			hid_interrupt();
		if (!dbus_connection_get_is_connected(bus)) {
			fprintf(stderr, "btmedia: D-Bus went away (Bluetooth off?)\n");
			out("info", "Bluetooth went off");
			break;
		}
	}
	if (visible)
		set_bool("Discoverable", 0);
	return 0;
}
