/*
 * Eltex, module 5, task 4: character device with read/write.
 * Based on ideas from the supplied examples:
 * https://pastebin.com/EDFLWM3m
 * https://appusajeev.wordpress.com/2011/06/18/writing-a-linux-character-device-driver/
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/err.h>
#include <linux/string.h>

#define DEVICE_NAME "eltex_chardev"
#define BUFFER_SIZE 256
#define DEFAULT_MESSAGE "Hello from chardev!\n"

static int major;
static struct class *device_class;
static atomic_t already_open = ATOMIC_INIT(0);
static DEFINE_MUTEX(msg_lock);
static char msg[BUFFER_SIZE] = DEFAULT_MESSAGE;
static size_t msg_len = sizeof(DEFAULT_MESSAGE) - 1;

static int device_open(struct inode *inode, struct file *file)
{
	int ret;

	if (iminor(inode) != 0)
		return -ENODEV;

	if (atomic_cmpxchg(&already_open, 0, 1)) {
		pr_err(DEVICE_NAME ": device is busy\n");
		return -EBUSY;
    }

	ret = nonseekable_open(inode, file);
	if (ret) {
		atomic_set(&already_open, 0);
		return ret;
    }

	pr_info(DEVICE_NAME ": device opened\n");
	return 0;
}

static int device_release(struct inode *inode, struct file *file)
{
	atomic_set(&already_open, 0);
	pr_info(DEVICE_NAME ": device closed\n");
	return 0;
}

static ssize_t device_read(struct file *file, char __user *buf,
                           size_t count, loff_t *offset)
{
	ssize_t ret;

	mutex_lock(&msg_lock);
	ret = simple_read_from_buffer(buf, count, offset, msg, msg_len);
	mutex_unlock(&msg_lock);

	return ret;
}

static ssize_t device_write(struct file *file, const char __user *buf,
                            size_t count, loff_t *offset)
{
	char tmp[BUFFER_SIZE];

	if (!count)
		return 0;

	if (count > BUFFER_SIZE) {
		pr_err(DEVICE_NAME ": message exceeds %d bytes\n", BUFFER_SIZE);
		return -ENOSPC;
    }

	if (copy_from_user(tmp, buf, count))
		return -EFAULT;

	mutex_lock(&msg_lock);
	memcpy(msg, tmp, count);
	msg_len = count;
	*offset = 0;
	mutex_unlock(&msg_lock);

	pr_info(DEVICE_NAME ": accepted %zu bytes\n", count);
	return count;
}

static const struct file_operations chardev_fops = {
	.owner = THIS_MODULE,
	.open = device_open,
	.release = device_release,
	.read = device_read,
	.write = device_write,
	.llseek = no_llseek,
};

static int __init chardev_init(void)
{
	struct device *dev;
	int ret;

	major = register_chrdev(0, DEVICE_NAME, &chardev_fops);
	if (major < 0) {
		pr_err(DEVICE_NAME ": registration failed: %d\n", major);
		return major;
    }

	device_class = class_create(DEVICE_NAME);
	if (IS_ERR(device_class)) {
		ret = PTR_ERR(device_class);
		goto err_unregister;
    }

	dev = device_create(device_class, NULL, MKDEV(major, 0),
                        NULL, DEVICE_NAME);
	if (IS_ERR(dev)) {
		ret = PTR_ERR(dev);
		goto err_class;
    }

	pr_info(DEVICE_NAME ": loaded successfully; major=%d minor=0\n", major);
	return 0;

err_class:
	class_destroy(device_class);
err_unregister:
	unregister_chrdev(major, DEVICE_NAME);
	pr_err(DEVICE_NAME ": initialization failed: %d\n", ret);
	return ret;
}

static void __exit chardev_exit(void)
{
	device_destroy(device_class, MKDEV(major, 0));
	class_destroy(device_class);
	unregister_chrdev(major, DEVICE_NAME);

	pr_info(DEVICE_NAME ": unloaded successfully\n");
}

module_init(chardev_init);
module_exit(chardev_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("KalininIlya");
MODULE_DESCRIPTION("Character device read/write via /dev");
