/* SPDX-License-Identifier: GPL-2.0 */
/*
 * btdbus.h: what btserial.c shares with the other programs linked into the
 * same binary (btscan.c, btmedia.c, btnotif.c): the D-Bus connection to bluetoothd,
 * a few calls on the adapter, and the pairing agent that says yes to
 * everything ("Just Works"; a PIN asked for is $NANOPEN_BT_PIN, else 0000).
 */
#ifndef BTDBUS_H
#define BTDBUS_H
#include <dbus/dbus.h>

#define ADAPTER		"/org/bluez/hci0"
#define AGENT_PATH	"/nanopen/agent"

extern DBusConnection *bus;
extern const char *me;		/* "btserial", "btmedia": for messages */

const char *addr_of(const char *path);	/* .../dev_AA_BB_.. -> AA:BB:.. */
int call(const char *method, DBusMessage *m);	/* blocking; unrefs m */
int set_bool(const char *prop, dbus_bool_t v);	/* Adapter1 properties */
int set_u32(const char *prop, dbus_uint32_t v);
int register_agent(void);		/* AGENT_PATH, as the default agent */
void reply(DBusMessage *msg, DBusMessage *r);
void dict_str(DBusMessageIter *d, const char *k, const char *v);	/* {sv} entries */
void dict_bool(DBusMessageIter *d, const char *k, dbus_bool_t v);
void dict_u16(DBusMessageIter *d, const char *k, dbus_uint16_t v);
DBusHandlerResult agent(DBusConnection *c, DBusMessage *msg, void *data);

int btscan_main(int argc, char **argv);
int btmedia_main(int argc, char **argv);
int btnotif_main(int argc, char **argv);
#endif
