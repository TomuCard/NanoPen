/* SPDX-License-Identifier: GPL-2.0-only */
/* Screen sleep (sleep.c), and what the drivers give it. */
#ifndef NANO7_SLEEP_H
#define NANO7_SLEEP_H
#include <linux/types.h>

/* sleep.c: none of these sleep, any context but interrupts */
void nano7_activity(void);	/* a touch or a button: the idle time starts again */
bool nano7_asleep(void);	/* asleep, or going to sleep */
void nano7_sleep(void);		/* turn the screen off (done on a work queue) */
void nano7_wake(void);		/* and back on */

/* the drivers' parts, called by sleep.c from its work queue (they sleep) */
void nano7_lcd_power(bool on);	/* lcd.c: the panel refresh */
void nano7_touch_power(bool on);	/* touch.c: the touch poll */

#endif
