#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/sched.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/fs.h>

#define BUFFER_SIZE 256
#define PROC_NAME "eltex_proc"
#define PROC_MODE 0644

static size_t len;
static char *msg;
static struct proc_dir_entry *entry;
static DEFINE_MUTEX(msg_lock);

static ssize_t read_proc(struct file *filp, char __user *buf, size_t count, loff_t *offp)
{
	ssize_t ret;
	mutex_lock(&msg_lock);
	ret = simple_read_from_buffer(buf, count, offp, msg, len);
	mutex_unlock(&msg_lock);
	return ret;
}

static ssize_t write_proc(struct file *filp, const char __user *buf, size_t count, loff_t *offp)
{
	char tmp[BUFFER_SIZE];

	if (count > BUFFER_SIZE)
		return -ENOSPC;

	if (copy_from_user(tmp, buf, count))
		return -EFAULT;

	mutex_lock(&msg_lock);
	memcpy(msg, tmp, count);
	len = count;
	mutex_unlock(&msg_lock);
	return count;
}

static const struct proc_ops proc_fops = {
	.proc_read = read_proc,
	.proc_write = write_proc,
	.proc_lseek = default_llseek,
};

static int __init proc_init(void)
{
	msg = kmalloc(BUFFER_SIZE, GFP_KERNEL);
	if (!msg)
		return -ENOMEM;

	entry = proc_create(PROC_NAME, PROC_MODE, NULL, &proc_fops);
	if (!entry) {
		kfree(msg);
		return -ENOMEM;
	}

	pr_info("proc_module: Loaded successfully.\n");
	return 0;
}

static void __exit proc_cleanup(void)
{
	proc_remove(entry);
	kfree(msg);

	pr_info("proc_module: Unloaded successfully.\n");
}

MODULE_LICENSE("GPL");
MODULE_AUTHOR("KalininIlya");

module_init(proc_init);
module_exit(proc_cleanup);
