/* SPDX-License-Identifier: GPL-2.0 */
/*
 * ui.h: small drawing and input helpers for the full-screen programs
 * (launcher, music). The iPod is held upright, Home below the screen (as
 * the classic iPods): the view is the panel itself, 240 x 432, x to the
 * right, y down. Drawing goes to a back buffer; ui_flush() copies it to
 * the framebuffer in one go (but the rows of a notification banner while
 * one is shown: notif.h).
 * Text uses the kernel's 8x8 font (code page 437), generated at build time:
 * at scale 1, 30 letters fit across the screen; at scale 2, 15.
 */
#ifndef UI_H
#define UI_H
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "font8x8.h"
#include "notif.h"
#include "lang.h"		/* L_...: the on-screen text, lang/NANOPEN_LANG.txt (tools/lang.py) */

#define VW 240
#define VH 432

static uint32_t *ui_fb, *ui_back;
static int ui_stride;
static size_t ui_len;

static __attribute__((unused)) int ui_open(void)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	int fd = open("/dev/fb0", O_RDWR);

	if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f) ||
	    v.xres != 240 || v.yres != 432 || v.bits_per_pixel != 32)
		return -1;
	ui_stride = f.line_length / 4;
	ui_len = f.smem_len;
	ui_fb = mmap(0, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	if (ui_fb == MAP_FAILED)
		return -1;
	ui_back = calloc(1, ui_len);
	return ui_back ? 0 : -1;
}

static __attribute__((unused)) void ui_flush(void)
{
	size_t top = (size_t)banner_rows() * ui_stride;

	memcpy(ui_fb + top, ui_back + top, ((size_t)ui_stride * 432 - top) * 4);
}

static inline void ui_px(int x, int y, uint32_t c)
{
	if ((unsigned)x < VW && (unsigned)y < VH)
		ui_back[y * ui_stride + x] = c;
}

static __attribute__((unused)) void ui_rect(int x, int y, int w, int h, uint32_t c)
{
	int x0 = x < 0 ? 0 : x, x1 = x + w < VW ? x + w : VW;

	for (int j = y < 0 ? 0 : y; j < y + h && j < VH; j++) {
		uint32_t *row = ui_back + j * ui_stride;

		for (int i = x0; i < x1; i++)
			row[i] = c;
	}
}

/* a filled rectangle with rounded corners (radius r) */
static __attribute__((unused)) void ui_round(int x, int y, int w, int h, int r, uint32_t c)
{
	for (int j = 0; j < h; j++) {
		int in = 0, dy = j < r ? r - j : j >= h - r ? j - (h - r - 1) : 0;

		if (dy) {
			while (in < r && (r - in) * (r - in) + dy * dy > r * r)
				in++;
		}
		ui_rect(x + in, y + j, w - 2 * in, 1, c);
	}
}

static __attribute__((unused)) void ui_glyph(int x, int y, unsigned char ch, int s, uint32_t fg)
{
	const unsigned char *g = font8x8 + ch * 8;

	for (int r = 0; r < 8; r++)
		for (int c = 0; c < 8; c++)
			if (g[r] & (0x80 >> c))
				ui_rect(x + c * s, y + r * s, s, s, fg);
}

/* UTF-8 to the font's code page (the accented letters it has; others '?') */
static const char *ui_next(const char *s, unsigned char *out)
{
	static const struct { unsigned u; unsigned char c; } map[] = {
		{ 0xe9, 0x82 }, { 0xe8, 0x8a }, { 0xea, 0x88 }, { 0xeb, 0x89 }, { 0xe0, 0x85 },
		{ 0xe1, 0xa0 }, { 0xe2, 0x83 }, { 0xe4, 0x84 }, { 0xe5, 0x86 }, { 0xe7, 0x87 },
		{ 0xed, 0xa1 }, { 0xef, 0x8b }, { 0xee, 0x8c }, { 0xf1, 0xa4 }, { 0xf3, 0xa2 },
		{ 0xf4, 0x93 }, { 0xf6, 0x94 }, { 0xfa, 0xa3 }, { 0xfb, 0x96 }, { 0xfc, 0x81 },
		{ 0xc4, 0x8e }, { 0xc5, 0x8f }, { 0xc9, 0x90 }, { 0xd6, 0x99 }, { 0xdc, 0x9a },
		{ 0xdf, 0xe1 }, { 0xd1, 0xa5 }, { 0xe6, 0x91 }, { 0xc6, 0x92 },
		{ 0xf9, 0x97 }, { 0xf2, 0x95 }, { 0xec, 0x8d }, { 0xff, 0x98 }, { 0xc7, 0x80 },
		{ 0xab, 0xae }, { 0xbb, 0xaf }, { 0xb0, 0xf8 }, { 0xb7, 0xfa }, { 0xa3, 0x9c },
		{ 0x2022, 0x07 }, { 0x263a, 0x01 },	/* btnotif shows an emoji as 0x263a */
	};
	unsigned u = (unsigned char)*s++;
	int more = u >= 0xf0 ? 3 : u >= 0xe0 ? 2 : u >= 0xc0 ? 1 : 0;

	if (more)
		u &= 0x3f >> more;
	while (more-- && (*s & 0xc0) == 0x80)
		u = u << 6 | (*s++ & 0x3f);
	*out = '?';
	if (u >= 0x20 && u < 0x7f)
		*out = (unsigned char)u;
	for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (map[i].u == u)
			*out = map[i].c;
	return s;
}

static __attribute__((unused)) int ui_text_w(const char *s, int sc)
{
	int n = 0;
	unsigned char c;

	while (*s) {
		s = ui_next(s, &c);
		n++;
	}
	return n * 8 * sc;
}

/* text at scale s, cut to max_w pixels (with ".." when cut); returns width */
static __attribute__((unused)) int ui_text(int x, int y, const char *s, int sc, uint32_t fg, int max_w)
{
	int x0 = x, cw = 8 * sc, fits = max_w <= 0 || ui_text_w(s, sc) <= max_w;

	while (*s) {
		unsigned char c;
		const char *n = ui_next(s, &c);

		if (!fits && x + 2 * cw > x0 + max_w) {	/* room for ".." only */
			ui_glyph(x, y, '.', sc, fg);
			ui_glyph(x + cw / 2, y, '.', sc, fg);
			return x + cw - x0;
		}
		ui_glyph(x, y, c, sc, fg);
		x += cw;
		s = n;
	}
	return x - x0;
}

/* text in lines of at most max_w pixels, cut between words (a word longer
 * than a line is split), at most max_lines (the last one ends in ".." if
 * text is left); returns the height used. x is the left edge, or with
 * centre set, the middle of each line. */
static __attribute__((unused)) int ui_wrap(int x, int y, const char *s, int sc, uint32_t fg,
					   int max_w, int max_lines, int centre)
{
	int cw = 8 * sc, per = max_w / cw, lines = 0;
	char l[128];

	while (*s && lines < max_lines && per > 0) {
		const char *p = s, *cut = NULL;
		int n = 0;
		unsigned char c;

		while (*p == ' ')
			p++;
		s = p;
		if (!*s)
			break;
		while (*p && n < per) {	/* letters, not bytes: é is two bytes */
			if (*p == ' ')
				cut = p;
			p = ui_next(p, &c);
			n++;
		}
		if (*p && *p != ' ' && cut && lines < max_lines - 1)
			p = cut;	/* end the line at the last space */
		else if (*p && lines == max_lines - 1)
			p = s + strlen(s);	/* the last line: ui_text() cuts it */
		snprintf(l, sizeof(l), "%.*s", (int)(p - s), s);
		n = ui_text_w(l, sc);
		ui_text(centre ? x - (n < max_w ? n : max_w) / 2 : x, y + lines * (cw + 4 * sc), l, sc, fg,
			max_w);
		lines++;
		s = p;
	}
	return lines * (cw + 4 * sc);
}

static __attribute__((unused)) int ui_text_wrap(int x, int y, const char *s, int sc, uint32_t fg,
						int max_w, int max_lines)
{
	return ui_wrap(x, y, s, sc, fg, max_w, max_lines, 0);
}

/* the same, each line centred on cx */
static __attribute__((unused)) int ui_text_wrap_c(int cx, int y, const char *s, int sc, uint32_t fg,
						  int max_w, int max_lines)
{
	return ui_wrap(cx, y, s, sc, fg, max_w, max_lines, 1);
}

static __attribute__((unused)) void ui_text_c(int cx, int y, const char *s, int sc, uint32_t fg)
{
	ui_text(cx - ui_text_w(s, sc) / 2, y, s, sc, fg, 0);
}

/*
 * The touch screen's file, and whether what it last said may have been
 * missed. The kernel sends an axis only when its value changes, so a
 * program that was not reading (it has just started, or comes back from
 * ui_drain()) and then gets a touch in line with the last one would keep
 * an old place on that axis. ui_touch_event() asks for both values then.
 */
static int ui_touch_fd = -1, ui_touch_stale;

static __attribute__((unused)) int ui_input(const char *want)
{
	char path[32], name[64];

	for (int i = 0; i < 8; i++) {
		int fd;

		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;
		name[0] = 0;
		ioctl(fd, EVIOCGNAME(sizeof(name)), name);
		if (strstr(name, want)) {
			if (!strcmp(want, "touch")) {
				ui_touch_fd = fd;
				ui_touch_stale = 1;
			}
			return fd;
		}
		close(fd);
	}
	return -1;
}

static __attribute__((unused)) void ui_drain(int fd)
{
	struct input_event e;

	while (fd >= 0 && read(fd, &e, sizeof(e)) == sizeof(e))
		;
	if (fd >= 0 && fd == ui_touch_fd)
		ui_touch_stale = 1;
}

/* touch reports to view coordinates: one finger, down / move / up */
struct ui_touch {
	int tx, ty, down, was;
	int x, y;		/* view position of the last report */
};

/* feeds one event; returns 1 on a SYN (x, y, down and was are then valid) */
static __attribute__((unused)) int ui_touch_event(struct ui_touch *t, const struct input_event *e)
{
	if (ui_touch_stale) {
		struct input_absinfo a;

		ui_touch_stale = 0;
		if (ioctl(ui_touch_fd, EVIOCGABS(ABS_X), &a) == 0)
			t->tx = a.value;
		if (ioctl(ui_touch_fd, EVIOCGABS(ABS_Y), &a) == 0)
			t->ty = a.value;
	}
	if (e->type == EV_ABS && e->code == ABS_X)
		t->tx = e->value;
	if (e->type == EV_ABS && e->code == ABS_Y)
		t->ty = e->value;
	if (e->type == EV_KEY && e->code == BTN_TOUCH)
		t->down = e->value;
	if (e->type != EV_SYN)
		return 0;
	t->x = t->tx;		/* the view is the panel */
	t->y = t->ty;
	return 1;
}

static __attribute__((unused)) unsigned long ui_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned long)ts.tv_sec * 1000ul + (unsigned long)(ts.tv_nsec / 1000000);
}
/*
 * A vertical list, the menus of every screen (as on the classic iPods):
 * lines UI_ROW_H high between y0 and y1, one highlighted (sel).
 * Touch: a drag up or down scrolls, a tap opens the line. Keys: Volume +
 * and - move the highlight (held, it repeats), Play/pause opens it.
 * Drawing: for (i = ui_list_first(&l); i < l.n && (y = ui_list_y(&l, i)) <
 * l.y1; i++) { ui_list_row(&l, i, y); ...the line's content... }, then
 * ui_list_bar(&l), then whatever sits above y0 and below y1.
 */
#define UI_ROW_H  44
#define UI_SEL    0xff1f6febu	/* the highlighted line */
#define UI_PRESS  0xff0b3d91u	/* the line under the finger */
#define UI_LINE   0xff21262du	/* between two lines */
#define UI_DRAG   10		/* a finger that moves this far scrolls */

struct ui_list {
	int n, sel, scroll, pressed;
	int y0, y1;
	int down_y, scroll0, drag;
};

static __attribute__((unused)) int ui_list_max(const struct ui_list *l)
{
	int h = l->n * UI_ROW_H - (l->y1 - l->y0);

	return h > 0 ? h : 0;
}

/* keeps sel and scroll in bounds, for a list whose length changed */
static __attribute__((unused)) void ui_list_fix(struct ui_list *l)
{
	if (l->sel >= l->n)
		l->sel = l->n ? l->n - 1 : 0;
	if (l->sel < 0)
		l->sel = 0;
	if (l->pressed >= l->n)
		l->pressed = -1;
	if (l->scroll > ui_list_max(l))
		l->scroll = ui_list_max(l);
	if (l->scroll < 0)
		l->scroll = 0;
}

/* scrolls just enough to show line sel */
static __attribute__((unused)) void ui_list_show(struct ui_list *l)
{
	if (l->sel * UI_ROW_H < l->scroll)
		l->scroll = l->sel * UI_ROW_H;
	else if ((l->sel + 1) * UI_ROW_H > l->scroll + l->y1 - l->y0)
		l->scroll = (l->sel + 1) * UI_ROW_H - (l->y1 - l->y0);
	ui_list_fix(l);
}

static __attribute__((unused)) int ui_list_at(const struct ui_list *l, int y)
{
	int i;

	if (y < l->y0 || y >= l->y1)
		return -1;
	i = (y - l->y0 + l->scroll) / UI_ROW_H;
	return i < l->n ? i : -1;
}

/* feeds a touch report (after ui_touch_event() returned 1, before t->was
 * = t->down); returns the line tapped, or -1. *redraw is set when the
 * list looks different. */
static __attribute__((unused)) int ui_list_touch(struct ui_list *l, const struct ui_touch *t, int *redraw)
{
	int tapped = -1;

	if (t->down && !t->was) {
		l->down_y = t->y;
		l->scroll0 = l->scroll;
		l->drag = 0;
		l->pressed = ui_list_at(l, t->y);
		*redraw = 1;
	} else if (t->down && !l->drag && abs(t->y - l->down_y) > UI_DRAG) {
		l->drag = 1;
		l->pressed = -1;
		*redraw = 1;
	}
	if (t->down && l->drag && l->scroll != l->scroll0 - (t->y - l->down_y)) {
		l->scroll = l->scroll0 - (t->y - l->down_y);
		ui_list_fix(l);
		*redraw = 1;
	}
	if (!t->down && t->was) {
		if (!l->drag && l->pressed >= 0 && ui_list_at(l, t->y) == l->pressed)
			tapped = l->sel = l->pressed;
		l->pressed = -1;
		*redraw = 1;
	}
	return tapped;
}

/* feeds a key event; returns the line to open (Play/pause), or -1 */
static __attribute__((unused)) int ui_list_key(struct ui_list *l, const struct input_event *e, int *redraw)
{
	if (e->type != EV_KEY || !e->value || !l->n)
		return -1;
	if (e->code == KEY_VOLUMEUP || e->code == KEY_VOLUMEDOWN) {
		int to = l->sel + (e->code == KEY_VOLUMEUP ? -1 : 1);

		if (to >= 0 && to < l->n) {
			l->sel = to;
			ui_list_show(l);
			*redraw = 1;
		}
	} else if (e->code == KEY_PLAYPAUSE && e->value == 1) {
		return l->sel;
	}
	return -1;
}

static __attribute__((unused)) int ui_list_first(const struct ui_list *l)
{
	return l->scroll / UI_ROW_H;
}

static __attribute__((unused)) int ui_list_y(const struct ui_list *l, int i)
{
	return l->y0 + i * UI_ROW_H - l->scroll;
}

/* a line's background: returns 1 when it is highlighted (or pressed) */
static __attribute__((unused)) int ui_list_row(const struct ui_list *l, int i, int y)
{
	if (i == l->pressed || i == l->sel) {
		ui_rect(0, y, VW, UI_ROW_H, i == l->pressed ? UI_PRESS : UI_SEL);
		return 1;
	}
	ui_rect(8, y + UI_ROW_H - 1, VW - 16, 1, UI_LINE);
	return 0;
}

/* a thin bar on the right when the list is longer than its band */
static __attribute__((unused)) void ui_list_bar(const struct ui_list *l)
{
	int h = l->y1 - l->y0, m = ui_list_max(l), bh;

	if (!m)
		return;
	bh = h * h / (l->n * UI_ROW_H);
	ui_rect(VW - 4, l->y0 + (h - bh) * l->scroll / m, 3, bh, 0xff484f58u);
}
#endif
