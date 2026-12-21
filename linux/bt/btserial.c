// SPDX-License-Identifier: GPL-2.0
/*
 * btserial: a Bluetooth serial port (RFCOMM, the Serial Port Profile) on
 * this iPod, for a phone. A "Bluetooth serial terminal" app on the phone
 * pairs with the iPod (NANOPEN_BT_NAME of .env), connects to it, and then lines of text go both
 * ways: what the phone sends is printed, each line read from the input goes
 * to the phone. The home screen's "Telephone" tile runs it in term
 * (perso/scripts/bt-phone). "bt on" first.
 *
 *   btserial [SECONDS]   visible to a search for SECONDS (default
 *                        $NANOPEN_BT_VISIBLE, else 180; 0:
 *                        as long as btserial runs); a phone already paired
 *                        can connect as long as btserial runs
 *
 * How: bluetoothd does the radio side. btserial registers with it, on one
 * D-Bus connection held for its whole life:
 *   - a pairing agent that says yes to every request ("Just Works": no code
 *     to compare; a phone that asks for a PIN gets $NANOPEN_BT_PIN, else
 *     0000: .env, passed on by bt-phone),
 *   - the Serial Port service (UUID 0x1101) on RFCOMM channel 1:
 *     bluetoothd announces it (SDP), waits on the channel, and hands each
 *     connection's socket to btserial (Profile1.NewConnection).
 * When btserial ends, bluetoothd drops both, and the iPod is hidden again.
 *
 * Security: while btserial runs, any device nearby can pair and connect,
 * without a code. Pairings live in RAM (gone at restart). Nothing is run
 * from what the phone sends: it is only printed.
 *
 * The same program is also btscan (bt/btscan.c), btmedia (bt/btmedia.c,
 * the music remote) and btnotif (bt/btnotif.c, the phone's notifications),
 * symlinks in the Bluetooth programs: one static copy of libdbus instead
 * of four. The agent and the D-Bus helpers below are shared (btdbus.h).
 *
 * One connection at a time: a second one is refused while the first is
 * open. The phone's line ends (\r, \n or \r\n) are shown as one line end;
 * lines sent to the phone end in \r\n, what terminal apps expect.
 */
#include "btdbus.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SPP_UUID	"00001101-0000-1000-8000-00805f9b34fb"
#define PROFILE_PATH	"/nanopen/serial"
#define CHANNEL		1

DBusConnection *bus;			/* shared with btmedia.c (btdbus.h) */
static int conn = -1;			/* the phone's RFCOMM socket, or -1 */
static char peer[64];			/* its D-Bus object path, for messages */
static volatile sig_atomic_t stop;

static void on_signal(int s)
{
	(void)s;
	stop = 1;
}

/* bluez's object path of a device -> its address, for what we print */
const char *addr_of(const char *path)
{
	static char a[18];
	const char *d = strstr(path, "dev_");
	int i;

	if (!d || strlen(d) < 21)
		return path;
	for (i = 0; i < 17; i++)
		a[i] = d[4 + i] == '_' ? ':' : d[4 + i];
	a[17] = 0;
	return a;
}

int call(const char *method, DBusMessage *m)
{
	DBusMessage *r;
	DBusError e;

	dbus_error_init(&e);
	r = dbus_connection_send_with_reply_and_block(bus, m, 10000, &e);
	dbus_message_unref(m);
	if (!r) {
		fprintf(stderr, "%s: %s: %s\n", me, method, e.message);
		dbus_error_free(&e);
		return -1;
	}
	dbus_message_unref(r);
	return 0;
}

int set_bool(const char *prop, dbus_bool_t v)
{
	const char *iface = "org.bluez.Adapter1";
	DBusMessage *m = dbus_message_new_method_call("org.bluez", ADAPTER,
						      "org.freedesktop.DBus.Properties", "Set");
	DBusMessageIter i, var;

	dbus_message_iter_init_append(m, &i);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &iface);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &prop);
	dbus_message_iter_open_container(&i, DBUS_TYPE_VARIANT, "b", &var);
	dbus_message_iter_append_basic(&var, DBUS_TYPE_BOOLEAN, &v);
	dbus_message_iter_close_container(&i, &var);
	return call(prop, m);
}

int set_u32(const char *prop, dbus_uint32_t v)
{
	const char *iface = "org.bluez.Adapter1";
	DBusMessage *m = dbus_message_new_method_call("org.bluez", ADAPTER,
						      "org.freedesktop.DBus.Properties", "Set");
	DBusMessageIter i, var;

	dbus_message_iter_init_append(m, &i);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &iface);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &prop);
	dbus_message_iter_open_container(&i, DBUS_TYPE_VARIANT, "u", &var);
	dbus_message_iter_append_basic(&var, DBUS_TYPE_UINT32, &v);
	dbus_message_iter_close_container(&i, &var);
	return call(prop, m);
}

/* {sv} entries for RegisterProfile (also btmedia.c's, btdbus.h) */
void dict_str(DBusMessageIter *d, const char *k, const char *v)
{
	DBusMessageIter e, var;

	dbus_message_iter_open_container(d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
	dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &k);
	dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "s", &var);
	dbus_message_iter_append_basic(&var, DBUS_TYPE_STRING, &v);
	dbus_message_iter_close_container(&e, &var);
	dbus_message_iter_close_container(d, &e);
}

void dict_u16(DBusMessageIter *d, const char *k, dbus_uint16_t v)
{
	DBusMessageIter e, var;

	dbus_message_iter_open_container(d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
	dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &k);
	dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "q", &var);
	dbus_message_iter_append_basic(&var, DBUS_TYPE_UINT16, &v);
	dbus_message_iter_close_container(&e, &var);
	dbus_message_iter_close_container(d, &e);
}

void dict_bool(DBusMessageIter *d, const char *k, dbus_bool_t v)
{
	DBusMessageIter e, var;

	dbus_message_iter_open_container(d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
	dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &k);
	dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "b", &var);
	dbus_message_iter_append_basic(&var, DBUS_TYPE_BOOLEAN, &v);
	dbus_message_iter_close_container(&e, &var);
	dbus_message_iter_close_container(d, &e);
}

static int register_profile(void)
{
	const char *path = PROFILE_PATH, *uuid = SPP_UUID;
	DBusMessage *m = dbus_message_new_method_call("org.bluez", "/org/bluez",
						      "org.bluez.ProfileManager1", "RegisterProfile");
	DBusMessageIter i, d;

	dbus_message_iter_init_append(m, &i);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_OBJECT_PATH, &path);
	dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &uuid);
	dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
	dict_str(&d, "Name", "NanoPen serial");
	dict_str(&d, "Role", "server");
	dict_u16(&d, "Channel", CHANNEL);
	dict_bool(&d, "RequireAuthentication", 0);
	dict_bool(&d, "RequireAuthorization", 0);
	dict_bool(&d, "AutoConnect", 0);
	dbus_message_iter_close_container(&i, &d);
	return call("RegisterProfile", m);
}

int register_agent(void)
{
	const char *path = AGENT_PATH, *cap = "NoInputNoOutput";
	DBusMessage *m = dbus_message_new_method_call("org.bluez", "/org/bluez",
						      "org.bluez.AgentManager1", "RegisterAgent");

	dbus_message_append_args(m, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_STRING, &cap,
				 DBUS_TYPE_INVALID);
	if (call("RegisterAgent", m))
		return -1;
	m = dbus_message_new_method_call("org.bluez", "/org/bluez", "org.bluez.AgentManager1",
					 "RequestDefaultAgent");
	dbus_message_append_args(m, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID);
	return call("RequestDefaultAgent", m);
}

void reply(DBusMessage *msg, DBusMessage *r)
{
	if (!r)
		r = dbus_message_new_method_return(msg);
	dbus_connection_send(bus, r, NULL);
	dbus_message_unref(r);
}

/* org.bluez.Agent1: yes to everything */
DBusHandlerResult agent(DBusConnection *c, DBusMessage *msg, void *data)
{
	const char *dev = "";
	DBusMessage *r = NULL;

	(void)c;
	(void)data;
	if (dbus_message_get_type(msg) != DBUS_MESSAGE_TYPE_METHOD_CALL)
		return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
	dbus_message_get_args(msg, NULL, DBUS_TYPE_OBJECT_PATH, &dev, DBUS_TYPE_INVALID);
	if (dbus_message_is_method_call(msg, "org.bluez.Agent1", "RequestPinCode")) {
		const char *pin = getenv("NANOPEN_BT_PIN");

		if (!pin || !*pin)
			pin = "0000";

		r = dbus_message_new_method_return(msg);
		dbus_message_append_args(r, DBUS_TYPE_STRING, &pin, DBUS_TYPE_INVALID);
		fprintf(stderr, "%s: %s asks for a PIN: %s\n", me, addr_of(dev), pin);
	} else if (dbus_message_is_method_call(msg, "org.bluez.Agent1", "RequestPasskey")) {
		dbus_uint32_t k = 0;

		r = dbus_message_new_method_return(msg);
		dbus_message_append_args(r, DBUS_TYPE_UINT32, &k, DBUS_TYPE_INVALID);
	} else if (dbus_message_is_method_call(msg, "org.bluez.Agent1", "RequestConfirmation") ||
		   dbus_message_is_method_call(msg, "org.bluez.Agent1", "RequestAuthorization")) {
		fprintf(stderr, "%s: pairing with %s\n", me, addr_of(dev));
	}
	/* AuthorizeService, DisplayPinCode, DisplayPasskey, Cancel, Release: an
	 * empty answer is a yes, or an acknowledgement */
	reply(msg, r);
	return DBUS_HANDLER_RESULT_HANDLED;
}

/* org.bluez.Profile1: bluetoothd hands over each connection's socket */
static DBusHandlerResult profile(DBusConnection *c, DBusMessage *msg, void *data)
{
	(void)c;
	(void)data;
	if (dbus_message_is_method_call(msg, "org.bluez.Profile1", "NewConnection")) {
		const char *dev = "";
		int fd = -1;

		if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_OBJECT_PATH, &dev,
					   DBUS_TYPE_UNIX_FD, &fd, DBUS_TYPE_INVALID) || fd < 0) {
			reply(msg, dbus_message_new_error(msg, "org.bluez.Error.Rejected", "no socket"));
			return DBUS_HANDLER_RESULT_HANDLED;
		}
		if (conn >= 0) {
			close(fd);
			fprintf(stderr, "btserial: %s refused: %s is connected\n", addr_of(dev), peer);
			reply(msg, dbus_message_new_error(msg, "org.bluez.Error.Rejected", "busy"));
			return DBUS_HANDLER_RESULT_HANDLED;
		}
		conn = fd;
		snprintf(peer, sizeof(peer), "%s", addr_of(dev));
		fprintf(stderr, "btserial: connected: %s\n", peer);
		reply(msg, NULL);
		return DBUS_HANDLER_RESULT_HANDLED;
	}
	if (dbus_message_is_method_call(msg, "org.bluez.Profile1", "RequestDisconnection")) {
		if (conn >= 0) {
			close(conn);
			conn = -1;
			fprintf(stderr, "btserial: %s disconnected\n", peer);
		}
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

/* what the phone sent: printed, with its line ends as \n */
static void from_phone(void)
{
	char b[512], o[512];
	ssize_t n = read(conn, b, sizeof(b));
	static int last_cr;
	int k = 0;

	if (n <= 0) {
		fprintf(stderr, "btserial: %s closed the connection\n", peer);
		close(conn);
		conn = -1;
		last_cr = 0;
		return;
	}
	for (ssize_t i = 0; i < n; i++) {
		if (b[i] == '\n' && last_cr) {
			last_cr = 0;
			continue;
		}
		last_cr = b[i] == '\r';
		o[k++] = b[i] == '\r' ? '\n' : b[i];
	}
	if (write(1, o, k) < 0)
		stop = 1;
}

/* a line of the input: to the phone, ending in \r\n */
static int to_phone(void)
{
	char line[512];
	size_t n;

	if (!fgets(line, sizeof(line) - 2, stdin))
		return -1;
	n = strcspn(line, "\r\n");
	if (conn < 0) {
		fprintf(stderr, "btserial: no phone connected, line not sent\n");
		return 0;
	}
	memcpy(line + n, "\r\n", 2);
	if (write(conn, line, n + 2) != (ssize_t)(n + 2))
		fprintf(stderr, "btserial: not sent: %s\n", strerror(errno));
	return 0;
}

const char *me = "btserial";	/* the program's name, for messages */

int main(int argc, char **argv)
{
	static const DBusObjectPathVTable agent_vt = { .message_function = agent };
	static const DBusObjectPathVTable profile_vt = { .message_function = profile };
	const char *vis = getenv("NANOPEN_BT_VISIBLE");
	unsigned secs = argc > 1 ? (unsigned)strtoul(argv[1], NULL, 10)
			: vis && *vis ? (unsigned)strtoul(vis, NULL, 10) : 180;
	int input_open = 1, dfd = -1;
	DBusError e;
	const char *name = strrchr(argv[0], '/');

	name = name ? name + 1 : argv[0];
	if (!strcmp(name, "btscan"))
		return btscan_main(argc, argv);
	if (!strcmp(name, "btmedia")) {
		me = "btmedia";
		return btmedia_main(argc, argv);
	}
	if (!strcmp(name, "btnotif")) {
		me = "btnotif";
		return btnotif_main(argc, argv);
	}
	setvbuf(stdin, NULL, _IONBF, 0);
	signal(SIGPIPE, SIG_IGN);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);

	dbus_error_init(&e);
	bus = dbus_bus_get(DBUS_BUS_SYSTEM, &e);
	if (!bus) {
		fprintf(stderr, "btserial: no system bus (\"bt on\" first): %s\n", e.message);
		return 1;
	}
	dbus_connection_register_object_path(bus, AGENT_PATH, &agent_vt, NULL);
	dbus_connection_register_object_path(bus, PROFILE_PATH, &profile_vt, NULL);
	if (register_agent() || register_profile())
		return 1;
	set_bool("Pairable", 1);
	set_u32("DiscoverableTimeout", secs);
	if (set_bool("Discoverable", 1))
		fprintf(stderr, "btserial: the iPod could not be made visible\n");
	fprintf(stderr, "btserial: serial port on RFCOMM channel %d; visible %s\n", CHANNEL,
		secs ? "for a while" : "while this runs");
	dbus_connection_get_unix_fd(bus, &dfd);

	while (!stop) {
		struct pollfd p[3] = {
			{ .fd = dfd, .events = POLLIN },
			{ .fd = conn, .events = POLLIN },
			{ .fd = input_open ? 0 : -1, .events = POLLIN },
		};

		/* what libdbus has already read is dispatched first */
		while (dbus_connection_dispatch(bus) == DBUS_DISPATCH_DATA_REMAINS)
			;
		if (poll(p, 3, 500) < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		if (p[0].revents)
			dbus_connection_read_write(bus, 0);
		if (conn >= 0 && p[1].fd == conn && p[1].revents)
			from_phone();
		if (input_open && p[2].revents && to_phone() < 0)
			input_open = 0;
		if (!dbus_connection_get_is_connected(bus)) {
			fprintf(stderr, "btserial: D-Bus went away (Bluetooth off?)\n");
			break;
		}
	}
	if (conn >= 0)
		close(conn);
	set_bool("Discoverable", 0);
	return 0;
}
