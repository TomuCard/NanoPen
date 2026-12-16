// SPDX-License-Identifier: GPL-2.0
/*
 * btlink: lines of text each way between this iPod and another Bluetooth
 * device, over one L2CAP channel. The other side is perso/pc/btlink.py on
 * a computer, or another btlink.
 *
 *   btlink ADDRESS [PSM]   opens the channel to the device at ADDRESS
 *   btlink -l [PSM]        waits for a device to open it, one at a time
 *
 * Each line read from the input goes out as one message, and each message
 * that comes in is printed as one line; what btlink itself has to say goes
 * to the error output. "bt on" first. With ADDRESS it ends when the input
 * ends or the other side closes; with -l it goes on waiting for the next
 * device, and an input that has ended only stops the sending.
 *
 * Over the air (perso/l2cap.h): one L2CAP channel on PSM 0x1001 unless
 * another is given, the first a program may listen on without privileges
 * on Linux. One message is one L2CAP packet: the line's bytes without its
 * end, 1 to 672 of them; a longer line is cut there.
 *
 * -l makes the iPod answer devices that call its address ("connectable");
 * it is not made visible to a search. It stays so until "bt off".
 */
#include <signal.h>
#include <stdlib.h>

#include "l2cap.h"

#define PSM	0x1001
#define MAX_MSG	L2_MAX

/* 0: the input ended, 1: the other side closed, -1: an error */
static int relay(int c, int *input_open, const char *peer)
{
	char line[MAX_MSG + 2], msg[MAX_MSG + 1];
	struct pollfd p[2] = { { .fd = c, .events = POLLIN }, { .fd = 0, .events = POLLIN } };

	for (;;) {
		p[1].fd = *input_open ? 0 : -1;
		if (poll(p, 2, -1) < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (p[0].revents) {
			ssize_t n = recv(c, msg, MAX_MSG, 0);

			if (n <= 0) {
				fprintf(stderr, "btlink: %s closed the channel%s%s\n", peer,
					n < 0 ? ": " : "", n < 0 ? strerror(errno) : "");
				return 1;
			}
			msg[n] = '\n';
			if (write(1, msg, n + 1) < 0)
				return -1;
		}
		if (*input_open && p[1].revents) {
			size_t n;

			if (!fgets(line, sizeof(line), stdin)) {
				*input_open = 0;
				return 0;
			}
			n = strcspn(line, "\r\n");
			if (!line[n]) {		/* no line end: longer than a message */
				int ch;

				fprintf(stderr, "btlink: line cut at %d bytes\n", MAX_MSG);
				n = MAX_MSG;
				while ((ch = getchar()) != EOF && ch != '\n')
					;
			}
			if (n && send(c, line, n, MSG_NOSIGNAL) != (ssize_t)n) {
				fprintf(stderr, "btlink: not sent: %s\n", strerror(errno));
				return 1;
			}
		}
	}
}

int main(int argc, char **argv)
{
	int listening = argc > 1 && !strcmp(argv[1], "-l");
	unsigned long psm = argc > 2 ? strtoul(argv[2], NULL, 0) : PSM;
	int s, r, input_open = 1;
	char peer[18];

	if (argc < 2 || argc > 3 || psm == 0 || psm > 0xffff) {
		fprintf(stderr, "usage: btlink XX:XX:XX:XX:XX:XX [PSM]   or   btlink -l [PSM]\n");
		return 2;
	}
	/* one line at a time from the input: poll() must not miss a buffered one */
	setvbuf(stdin, NULL, _IONBF, 0);
	signal(SIGPIPE, SIG_IGN);
	if (!listening) {
		s = l2_connect(argv[1], psm);
		if (s < 0) {
			fprintf(stderr, "btlink: no channel to %s, PSM 0x%04lx: %s\n", argv[1], psm, strerror(errno));
			if (errno == ECONNREFUSED)
				fprintf(stderr, "btlink: the device is there; it refused, or nothing listens on that PSM\n");
			else if (errno == EINVAL)
				fprintf(stderr, "usage: btlink XX:XX:XX:XX:XX:XX [PSM]   or   btlink -l [PSM]\n");
			return errno == EINVAL ? 2 : 1;
		}
		l2_peer(s, peer);
		fprintf(stderr, "btlink: channel open to %s\n", peer);
		r = relay(s, &input_open, peer);
		close(s);
		return r < 0;
	}
	s = l2_listen(psm);
	if (s < 0) {
		fprintf(stderr, "btlink: cannot wait on PSM 0x%04lx: %s%s\n", psm, strerror(errno),
			errno == EADDRINUSE ? "" : "; \"bt on\" first");
		return 1;
	}
	r = l2_connectable();
	if (r)
		fprintf(stderr, "btlink: the iPod was not made connectable (%s)\n",
			r < 0 ? strerror(errno) : "refused");
	fprintf(stderr, "btlink: waiting on PSM 0x%04lx\n", psm);
	for (;;) {
		int c = accept(s, NULL, NULL);

		if (c < 0) {
			if (errno == EINTR)
				continue;
			fprintf(stderr, "btlink: accept: %s\n", strerror(errno));
			return 1;
		}
		l2_peer(c, peer);
		fprintf(stderr, "btlink: channel open from %s\n", peer);
		while (relay(c, &input_open, peer) == 0)
			;	/* the input ended: go on receiving */
		close(c);
	}
}
