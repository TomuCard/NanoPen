// SPDX-License-Identifier: GPL-2.0-only
/*
 * Screen sleep for the iPod nano 7G: the screen turns off after
 * nano7_sleep.idle_secs (180 by default, 0 = never) without a touch or a
 * button press, or at a short press of Power (buttons.c); Power or Home
 * turns it back on.
 *
 * Off is:
 *  - the backlight off: PMU register 0x26 bit 0 (the iOS port's N31PMU.cpp,
 *    n31_pmu_set_backlight(), which turns it off the same way on real
 *    iPods); only that bit changes, so the brightness (0x24, 0x25) stays;
 *  - no frame sent to the panel (lcd.c; the panel itself stays on: put
 *    to sleep, it stopped the touch screen until the next restart);
 *  - the touch screen not polled (touch.c).
 * Programs keep running (music plays on, Bluetooth stays connected), and
 * Play/Pause and Volume still work.
 *
 * /sys/module/nano7_sleep/parameters/asleep reads 1 while the screen is
 * off (or going off); writing 1 or 0 turns it off or on, as Power does.
 * idle_secs can be changed there too.
 *
 * The changes run one at a time on a work queue of their own (they sleep:
 * the PMU is on I2C, the panel waits for a frame). The idle time costs
 * nothing between checks: activity only notes the time, and the check runs
 * when the time could be up, then again for what is left.
 */
#include <linux/init.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/moduleparam.h>
#include <linux/printk.h>
#include <linux/workqueue.h>

#include "nano7-pmu.h"
#include "nano7-sleep.h"

#undef MODULE_PARAM_PREFIX
#define MODULE_PARAM_PREFIX "nano7_sleep."

#define PMU_BACKLIGHT	0x26
#define BACKLIGHT_ON	0x01

static struct workqueue_struct *sleep_wq;
static struct work_struct change_work;
static struct delayed_work idle_work;
static bool want_off;		/* what was asked last */
static bool is_off;		/* what is done (change_work only) */
static unsigned long last_activity;
static unsigned int idle_secs = 180;

void nano7_activity(void)
{
	WRITE_ONCE(last_activity, jiffies);
}

bool nano7_asleep(void)
{
	return READ_ONCE(want_off);
}

static void ask(bool off)
{
	WRITE_ONCE(want_off, off);
	if (sleep_wq)
		queue_work(sleep_wq, &change_work);
}

void nano7_sleep(void)
{
	ask(true);
}

void nano7_wake(void)
{
	ask(false);
}

/* the idle check, at the time the screen would turn off */
static void idle_arm(void)
{
	unsigned int secs = READ_ONCE(idle_secs);
	long left;

	if (!sleep_wq)
		return;
	if (!secs || READ_ONCE(want_off)) {
		cancel_delayed_work(&idle_work);
		return;
	}
	left = (long)(READ_ONCE(last_activity) + (unsigned long)secs * HZ - jiffies);
	mod_delayed_work(sleep_wq, &idle_work, left > 0 ? left : 0);
}

static void idle_check(struct work_struct *w)
{
	unsigned int secs = READ_ONCE(idle_secs);

	if (!secs || READ_ONCE(want_off))
		return;
	if (time_after_eq(jiffies, READ_ONCE(last_activity) + (unsigned long)secs * HZ)) {
		pr_info("nano7-sleep: %u s without a touch or a button\n", secs);
		ask(true);
	} else {
		idle_arm();
	}
}

static void change(struct work_struct *w)
{
	bool off;
	int was;

	while ((off = READ_ONCE(want_off)) != is_off) {
		if (off) {
			was = nano7_pmu_update_bits(PMU_BACKLIGHT, BACKLIGHT_ON, 0);
			nano7_touch_power(false);
			nano7_lcd_power(false);
			cancel_delayed_work(&idle_work);
		} else {
			nano7_touch_power(true);
			nano7_lcd_power(true);
			was = nano7_pmu_update_bits(PMU_BACKLIGHT, BACKLIGHT_ON, BACKLIGHT_ON);
			nano7_activity();
			idle_arm();
		}
		is_off = off;
		if (was < 0)
			pr_warn("nano7-sleep: screen %s, the backlight did not change (PMU 26 unreadable)\n",
				off ? "off" : "on");
		else
			pr_info("nano7-sleep: screen %s (PMU 26 was %02x)\n", off ? "off" : "on", was);
	}
}

static int asleep_set(const char *val, const struct kernel_param *kp)
{
	bool off;
	int ret = kstrtobool(val, &off);

	if (ret)
		return ret;
	if (!off)
		nano7_activity();
	ask(off);
	return 0;
}

static int asleep_get(char *buf, const struct kernel_param *kp)
{
	return sprintf(buf, "%d\n", READ_ONCE(want_off));
}

static const struct kernel_param_ops asleep_ops = { .set = asleep_set, .get = asleep_get };
module_param_cb(asleep, &asleep_ops, NULL, 0644);
MODULE_PARM_DESC(asleep, "1 while the screen is off; write 1 or 0 to turn it off or on");

static int idle_set(const char *val, const struct kernel_param *kp)
{
	int ret = param_set_uint(val, kp);

	if (!ret)
		idle_arm();
	return ret;
}

static const struct kernel_param_ops idle_ops = { .set = idle_set, .get = param_get_uint };
module_param_cb(idle_secs, &idle_ops, &idle_secs, 0644);
MODULE_PARM_DESC(idle_secs, "seconds without a touch or a button before the screen turns off (0: never)");

static int __init nano7_sleep_init(void)
{
	sleep_wq = alloc_ordered_workqueue("nano7-sleep", WQ_HIGHPRI | WQ_MEM_RECLAIM);
	if (!sleep_wq)
		return -ENOMEM;
	INIT_WORK(&change_work, change);
	INIT_DELAYED_WORK(&idle_work, idle_check);
	nano7_activity();
	if (READ_ONCE(want_off))	/* asked on the kernel command line */
		queue_work(sleep_wq, &change_work);
	idle_arm();
	pr_info("nano7-sleep: screen off after %u s idle or a short Power press\n", idle_secs);
	return 0;
}
late_initcall(nano7_sleep_init);
