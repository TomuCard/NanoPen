/* SPDX-License-Identifier: GPL-2.0 */
/*
 * l2cap.h: one Bluetooth L2CAP channel to another device, for the personal
 * programs (tools/btlink.c, apps/telecommande.c). "bt on" first.
 *
 * A channel is a connection-oriented L2CAP channel in basic mode on a PSM
 * (a 16-bit number, odd, 0x1001 or more for a program without privileges
 * on Linux). What is sent with one send() arrives as one recv(), up to
 * L2_MAX bytes (L2CAP's default largest packet). The iPod's kernel has
 * classic Bluetooth only (no RFCOMM, no LE), so L2CAP is what there is.
 * Two devices with Bluetooth 2.1 or later pair by themselves, without a
 * question and without keeping a key, and encrypt the link before the
 * channel opens: nothing says who the other device is.
 */
#ifndef PERSO_L2CAP_H
#define PERSO_L2CAP_H

#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#define L2_MAX			672
#define BTPROTO_L2CAP		0
#define BTPROTO_HCI		1
#define HCI_DEV_NONE		0xffff
#define HCI_CHANNEL_CONTROL	3
#define MGMT_OP_SET_CONNECTABLE	0x0007

struct sockaddr_l2 {
	sa_family_t l2_family;
	uint16_t l2_psm;	/* little-endian, as the CPU */
	uint8_t l2_bdaddr[6];	/* last byte of the written address first */
	uint16_t l2_cid;
	uint8_t l2_bdaddr_type;
};

/* the other end of an open channel, as XX:XX:XX:XX:XX:XX (out: 18 bytes) */
static __attribute__((unused)) void l2_peer(int fd, char *out)
{
	struct sockaddr_l2 a = { 0 };
	socklen_t len = sizeof(a);
	const uint8_t *b = a.l2_bdaddr;

	getpeername(fd, (struct sockaddr *)&a, &len);
	sprintf(out, "%02X:%02X:%02X:%02X:%02X:%02X", b[5], b[4], b[3], b[2], b[1], b[0]);
}

/* a channel to the device at addr ("XX:XX:XX:XX:XX:XX"); -1 and errno */
static __attribute__((unused)) int l2_connect(const char *addr, unsigned psm)
{
	struct sockaddr_l2 a = { .l2_family = AF_BLUETOOTH };
	unsigned b[6];
	int s, i;

	if (sscanf(addr, "%x:%x:%x:%x:%x:%x", &b[5], &b[4], &b[3], &b[2], &b[1], &b[0]) != 6) {
		errno = EINVAL;
		return -1;
	}
	s = socket(AF_BLUETOOTH, SOCK_SEQPACKET | SOCK_CLOEXEC, BTPROTO_L2CAP);
	if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) < 0)
		goto fail;
	for (i = 0; i < 6; i++)
		a.l2_bdaddr[i] = (uint8_t)b[i];
	a.l2_psm = (uint16_t)psm;
	if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0)
		return s;
fail:
	i = errno;
	if (s >= 0)
		close(s);
	errno = i;
	return -1;
}

/*
 * Controller 0 answers devices that call its address ("connectable"),
 * through the kernel's management socket, as bt/btaddr.c talks to it. It
 * is not made visible to a search, and stays so until "bt off".
 * 0, or the management status, or -1 and errno.
 */
static __attribute__((unused)) int l2_connectable(void)
{
	struct { unsigned short family, dev, channel; } a = { AF_BLUETOOTH, HCI_DEV_NONE, HCI_CHANNEL_CONTROL };
	uint8_t cmd[7] = { MGMT_OP_SET_CONNECTABLE, 0, 0, 0, 1, 0, 1 }, rsp[64];
	struct pollfd p = { .events = POLLIN };
	int r = -1, s = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, BTPROTO_HCI);

	p.fd = s;
	if (s >= 0 && bind(s, (struct sockaddr *)&a, sizeof(a)) == 0 &&
	    write(s, cmd, sizeof(cmd)) == (ssize_t)sizeof(cmd)) {
		r = 0;
		/* command status (event 2): byte 8 is the status */
		if (poll(&p, 1, 3000) > 0 && read(s, rsp, sizeof(rsp)) >= 9 && rsp[0] == 2)
			r = rsp[8];
	}
	if (s >= 0)
		close(s);
	return r;
}

/* this iPod's own Bluetooth address, as XX:XX:XX:XX:XX:XX (out: 18 bytes); 0 or -1 */
static __attribute__((unused)) int l2_own_addr(char *out)
{
	/* the start of the kernel's struct hci_dev_info; HCIGETDEVINFO fills it */
	struct { uint16_t dev_id; char name[8]; uint8_t bdaddr[6]; uint8_t rest[160]; } di = { 0 };
	int r, s = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, BTPROTO_HCI);
	const uint8_t *b = di.bdaddr;

	if (s < 0)
		return -1;
	r = ioctl(s, _IOR('H', 211, int), &di);
	close(s);
	if (r < 0)
		return -1;
	sprintf(out, "%02X:%02X:%02X:%02X:%02X:%02X", b[5], b[4], b[3], b[2], b[1], b[0]);
	return 0;
}

/* a socket that waits for channels on psm (accept() gives them); -1 and errno */
static __attribute__((unused)) int l2_listen(unsigned psm)
{
	struct sockaddr_l2 a = { .l2_family = AF_BLUETOOTH, .l2_psm = (uint16_t)psm };
	int s = socket(AF_BLUETOOTH, SOCK_SEQPACKET | SOCK_CLOEXEC, BTPROTO_L2CAP), e;

	if (s >= 0 && bind(s, (struct sockaddr *)&a, sizeof(a)) == 0 && listen(s, 1) == 0)
		return s;
	e = errno;
	if (s >= 0)
		close(s);
	errno = e;
	return -1;
}
#endif
