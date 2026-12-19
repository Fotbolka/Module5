#include <linux/module.h>    // included for all kernel modules
#include <linux/kernel.h>    // included for KERN_INFO
#include <linux/init.h>      // included for __init and __exit macros

MODULE_LICENSE("Fotbolka");
MODULE_AUTHOR("KalininIlya");
MODULE_DESCRIPTION("Kernel module for Ilya");

static int count = 1;
module_param(count, int, 0444);
MODULE_PARM_DESC(count, "Number of greetings");

static int __init hello_init(void)
{
	if (count < 1 || count > 10) {
		pr_err("hello: Invalid count. Expected 1-10. \n");
		return -EINVAL;
	}
	for (int i = 0; i < count; i++) {
		pr_info("hello: Hello World! (%d/%d)\n",
			i + 1, count);
	}

	pr_info("hello: Module loaded successfully.\n");

	return 0;    // Non-zero return means that the module couldn't be loaded.
}

static void __exit hello_cleanup(void)
{
	pr_info("hello: Module unloaded successfully.\n");
}

module_init(hello_init);
module_exit(hello_cleanup);
