#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/netfilter.h>
#include <linux/netfilter_ipv4.h>
#include <linux/skbuff.h>
#include <linux/ip.h>
#include <linux/inet.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/spinlock.h>
#include <net/net_namespace.h>

#define MAX_IPS 128
#define PROC_NAME "eltex_blacklist"
#define CMD_SIZE 64

static __be32 blacklist[MAX_IPS];
static unsigned int ip_count;

static DEFINE_SPINLOCK(blacklist_lock);

static struct proc_dir_entry *proc_entry;
static struct nf_hook_ops nfout;

static unsigned int hook_func_out(
	void *priv,
	struct sk_buff *skb,
	const struct nf_hook_state *state)
{
	struct iphdr *ip_header;
	__be32 dst;
	unsigned int i;
	bool blocked = false;

	if (!skb)
		return NF_ACCEPT;

	if (!pskb_may_pull(skb, sizeof(struct iphdr)))
		return NF_ACCEPT;

	ip_header = ip_hdr(skb);
	dst = ip_header->daddr;

	spin_lock_bh(&blacklist_lock);

	for (i = 0; i < ip_count; i++) {
		if (blacklist[i] == dst) {
		blocked = true;
		break;
		}
	}

	spin_unlock_bh(&blacklist_lock);

	if (blocked) {
		pr_info_ratelimited("eltex_nf: blocked packet to %pI4\n", &dst);

	return NF_DROP;
	}

	return NF_ACCEPT;
}

static int blacklist_show(struct seq_file *m, void *v)
{
	__be32 snapshot[MAX_IPS];
	unsigned int count;
	unsigned int i;

	spin_lock_bh(&blacklist_lock);

	count = ip_count;
	memcpy(snapshot, blacklist,
	count * sizeof(snapshot[0]));

	spin_unlock_bh(&blacklist_lock);

	for (i = 0; i < count; i++)
		seq_printf(m, "%pI4\n", &snapshot[i]);

	return 0;
}

static int blacklist_open(struct inode *inode, struct file *file)
{
	return single_open(file, blacklist_show, NULL);
}

static ssize_t blacklist_write(
	struct file *file,
	const char __user *buffer,
	size_t count,
	loff_t *pos)
{
	char input[CMD_SIZE];
	char action[8];
	char address[16];
	char extra[2];
	__be32 ip;
	const char *end;
	unsigned int i;
	int ret = 0;

	if (count == 0 || count >= sizeof(input))
		return -EINVAL;

	if (copy_from_user(input, buffer, count))
		return -EFAULT;

	input[count] = '\0';

	if (sscanf(input, "%7s %15s %1s", action, address, extra) != 2)
	return -EINVAL;

	if (!in4_pton(address, -1, (u8 *)&ip, -1, &end) || *end != '\0')
		return -EINVAL;

	spin_lock_bh(&blacklist_lock);

	for (i = 0; i < ip_count; i++) {
		if (blacklist[i] == ip)
			break;
	}

	if (strcmp(action, "add") == 0) {
		if (i < ip_count) {
			ret = -EEXIST;
		} else if (ip_count >= MAX_IPS) {
			ret = -ENOSPC;
		} else {
			blacklist[ip_count++] = ip;
		}
	} else if (strcmp(action, "del") == 0) {
		if (i == ip_count) {
			ret = -ENOENT;
		} else {
			blacklist[i] = blacklist[ip_count - 1];
			ip_count--;
		}
	} else {
		ret = -EINVAL;
	}

	spin_unlock_bh(&blacklist_lock);

	if (ret)
		return ret;

	pr_info("eltex_nf: %s %pI4\n", action, &ip);

	return count;
}

static const struct proc_ops blacklist_ops = {
	.proc_open = blacklist_open,
	.proc_read = seq_read,
	.proc_write = blacklist_write,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

static int __init init_main(void)
{
	int ret;

	proc_entry = proc_create(PROC_NAME, 0644, NULL, &blacklist_ops);

	if (!proc_entry)
		return -ENOMEM;

	nfout.hook = hook_func_out;
	nfout.hooknum = NF_INET_LOCAL_OUT;
	nfout.pf = NFPROTO_IPV4;
	nfout.priority = NF_IP_PRI_FIRST;

	ret = nf_register_net_hook(&init_net, &nfout);

	if (ret) {
		proc_remove(proc_entry);
		return ret;
	}

	pr_info("eltex_nf: module loaded\n");

	return 0;
}

static void __exit cleanup_main(void)
{
	nf_unregister_net_hook(&init_net, &nfout);

	proc_remove(proc_entry);

	pr_info("eltex_nf: module unloaded\n");
}

module_init(init_main);
module_exit(cleanup_main);

MODULE_AUTHOR("Kalinin Ilya");
MODULE_DESCRIPTION("Eltex outgoing IPv4 blacklist filter");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.0");
