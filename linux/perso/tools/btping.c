// SPDX-License-Identifier: GPL-2.0
/*
 * btping ADDRESS [COUNT]: asks a Bluetooth device to answer COUNT (5) echo
 * requests and prints how long each took, as BlueZ's l2ping does. Any
 * device answers them, paired or not, so this is the shortest check that
 * data goes to another device and comes back: "bt on" first, then the
 * address as "bt scan" shows it.
 *
 * It is also the smallest example of a Bluetooth socket here: a raw L2CAP
 * socket, connect() makes the radio link, and what is written and read are
 * L2CAP signalling commands (code, identifier, length, data).
 */
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define BTPROTO_L2CAP	0
#define ECHO_REQ	0x08
#define ECHO_RSP	0x09
#define SIZE		44	/* bytes of data in each request, as l2ping */

struct sockaddr_l2 {
	sa_family_t l2_family;
	uint16_t l2_psm;
	uint8_t l2_bdaddr[6];	/* last byte of the written address first */
	uint16_t l2_cid;
	uint8_t l2_bdaddr_type;
};

static long ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
	struct sockaddr_l2 a = { .l2_family = AF_BLUETOOTH };
	unsigned int b[6];
	uint8_t buf[4 + SIZE], in[512];
	int s, i, n = argc > 2 ? atoi(argv[2]) : 5, got = 0;
	long t0, sum = 0, lo = 0, hi = 0;

	if (argc < 2 || sscanf(argv[1], "%x:%x:%x:%x:%x:%x", &b[5], &b[4], &b[3], &b[2], &b[1], &b[0]) != 6) {
		fprintf(stderr, "usage: btping XX:XX:XX:XX:XX:XX [COUNT]\n");
		return 2;
	}
	s = socket(AF_BLUETOOTH, SOCK_RAW, BTPROTO_L2CAP);
	if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
		fprintf(stderr, "btping: no Bluetooth (%s); \"bt on\" first\n", strerror(errno));
		return 1;
	}
	for (i = 0; i < 6; i++)
		a.l2_bdaddr[i] = (uint8_t)b[i];
	t0 = ms_now();
	if (connect(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
		fprintf(stderr, "btping: no link to %s after %ld ms: %s\n", argv[1], ms_now() - t0, strerror(errno));
		return 1;
	}
	printf("btping: link to %s in %ld ms\n", argv[1], ms_now() - t0);
	for (i = 0; i < n; i++) {
		struct pollfd p = { .fd = s, .events = POLLIN };
		uint8_t id = (uint8_t)(200 + i);
		long t;
		int r, k;

		buf[0] = ECHO_REQ;
		buf[1] = id;
		buf[2] = SIZE;
		buf[3] = 0;
		for (k = 0; k < SIZE; k++)
			buf[4 + k] = (uint8_t)('A' + k % 20);
		t0 = ms_now();
		if (write(s, buf, sizeof(buf)) != (ssize_t)sizeof(buf)) {
			fprintf(stderr, "btping: send: %s\n", strerror(errno));
			break;
		}
		for (;;) {
			if (poll(&p, 1, 5000) <= 0) {
				printf("btping: no answer to request %d in 5 s\n", i + 1);
				break;
			}
			r = read(s, in, sizeof(in));
			if (r < 0) {
				fprintf(stderr, "btping: receive: %s\n", strerror(errno));
				goto out;
			}
			if (r < 4 || in[0] != ECHO_RSP || in[1] != id)
				continue;
			t = ms_now() - t0;
			printf("btping: %d bytes back, request %d: %ld ms\n", r - 4, i + 1, t);
			sum += t;
			lo = !got || t < lo ? t : lo;
			hi = t > hi ? t : hi;
			got++;
			break;
		}
		if (i + 1 < n)
			usleep(500000);
	}
out:
	if (got)
		printf("btping: %d of %d answered, %ld / %ld / %ld ms (shortest / mean / longest)\n",
		       got, n, lo, sum / got, hi);
	else
		printf("btping: 0 of %d answered\n", n);
	close(s);
	return got ? 0 : 1;
}
