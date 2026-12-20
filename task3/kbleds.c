// Adapted from the two examples supplied for Module 5, Task 3:
// https://pastebin.com/r46SDJzs
// https://pastebin.com/qEKTZZcB

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kd.h>
#include <linux/tty.h>
#include <linux/tty_driver.h>
#include <linux/tty_port.h>
#include <linux/vt.h>
#include <linux/vt_kern.h>
#include <linux/console.h>
#include <linux/console_struct.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>
#include <linux/mutex.h>

#define BLINK_DELAY_MS 500
#define ALL_LEDS_ON 0x07
#define RESTORE_LEDS 0xFF

static struct delayed_work blink_work;
static struct kobject *led_kobj;
static DEFINE_MUTEX(led_lock);

static unsigned int mask;
static unsigned int console_index;
static bool blink_on;
static bool stopping;

/* Only the VT selected at initialization is controlled. */
static int apply_leds(unsigned int value)
{
	struct vc_data *vc;
	struct tty_struct *tty = NULL;
	int ret = -ENODEV;

	console_lock();

	if (console_index >= MAX_NR_CONSOLES)
		goto out;

	vc = vc_cons[console_index].d;
	if (!vc)
		goto out;

	tty = tty_port_tty_get(&vc->port);
	if (!tty || tty->driver_data != vc ||
	    !tty->ops || !tty->ops->ioctl)
		goto out;

	ret = tty->ops->ioctl(tty, KDSETLED, value);

out:
	console_unlock();
	if (tty)
		tty_kref_put(tty);
	return ret;
}

/* Process context, rather than a timer's atomic context. */
static void blink_func(struct work_struct *work)
{
	int ret;

	mutex_lock(&led_lock);

	if (stopping || !mask)
		goto out;

	ret = apply_leds(blink_on ? 0 : mask);
	if (ret) {
		pr_err("kbleds: ioctl failed: %d\n", ret);
		goto out;
	}

	blink_on = !blink_on;
	schedule_delayed_work(&blink_work,
			      msecs_to_jiffies(BLINK_DELAY_MS));

out:
	mutex_unlock(&led_lock);
}

static ssize_t mask_show(struct kobject *kobj,
			 struct kobj_attribute *attr, char *buf)
{
	unsigned int value;

	mutex_lock(&led_lock);
	value = mask;
	mutex_unlock(&led_lock);

	return sysfs_emit(buf, "%u\n", value);
}

static ssize_t mask_store(struct kobject *kobj,
			  struct kobj_attribute *attr,
			  const char *buf, size_t count)
{
	unsigned int value;
	int ret;

	ret = kstrtouint(buf, 10, &value);
	if (ret || value > ALL_LEDS_ON) {
		pr_err("kbleds: invalid mask; expected 0-7\n");
		return -EINVAL;
	}

	mutex_lock(&led_lock);

	ret = apply_leds(value);
	if (ret) {
		pr_err("kbleds: ioctl failed: %d\n", ret);
		goto out;
	}

	mask = value;
	blink_on = (value != 0);

	if (mask)
		mod_delayed_work(system_wq, &blink_work,
				 msecs_to_jiffies(BLINK_DELAY_MS));

	pr_info("kbleds: mask changed to %u\n", mask);

out:
	mutex_unlock(&led_lock);
	if (ret)
		return ret;
	return count;
}

static struct kobj_attribute mask_attribute =
	__ATTR(mask, 0644, mask_show, mask_store);

static int __init kbleds_init(void)
{
	int ret;

	INIT_DELAYED_WORK(&blink_work, blink_func);

	console_lock();
	console_index = fg_console;
	console_unlock();

	/* Start with the LEDs off. Do not start a broken module. */
	ret = apply_leds(0);
	if (ret) {
		pr_err("kbleds: cannot control VT: %d\n", ret);
		return ret;
	}

	led_kobj = kobject_create_and_add("kbleds", kernel_kobj);
	if (!led_kobj) {
		apply_leds(RESTORE_LEDS);
		return -ENOMEM;
	}

	ret = sysfs_create_file(led_kobj, &mask_attribute.attr);
	if (ret) {
		kobject_put(led_kobj);
		apply_leds(RESTORE_LEDS);
		return ret;
	}

	pr_info("kbleds: loaded successfully; VT %u\n",
		console_index + 1);
	return 0;
}

static void __exit kbleds_cleanup(void)
{
	int ret;

	sysfs_remove_file(led_kobj, &mask_attribute.attr);

	mutex_lock(&led_lock);
	stopping = true;
	mutex_unlock(&led_lock);

	cancel_delayed_work_sync(&blink_work);

	ret = apply_leds(RESTORE_LEDS);
	if (ret)
		pr_warn("kbleds: LED restore failed: %d\n", ret);

	kobject_put(led_kobj);
	pr_info("kbleds: unloaded successfully\n");
}

MODULE_LICENSE("GPL");
MODULE_AUTHOR("KalininIlya");
MODULE_DESCRIPTION("Keyboard LED blinking via ioctl and sysfs");

module_init(kbleds_init);
module_exit(kbleds_cleanup);
