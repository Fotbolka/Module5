#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/netlink.h>
#include <linux/skbuff.h>
#include <net/sock.h>
#include <net/net_namespace.h>
#include <net/netlink.h>

#define NETLINK_USER 31
#define MAX_PAYLOAD 1024

static struct sock *nl_sk;

static void hello_nl_recv_msg(struct sk_buff *skb)
{
	struct nlmsghdr *nlh;
	struct sk_buff *skb_out;
	u32 portid;
	int len;
	int res;
	const char reply[] = "Hello from kernel";

	nlh = nlmsg_hdr(skb);

	if (!nlmsg_ok(nlh, skb->len)) {
		pr_err("eltex_netlink: invalid message\n");
		return;
	}

	len = nlmsg_len(nlh);

	if (len <= 0 || len > MAX_PAYLOAD) {
		pr_err("eltex_netlink: invalid payload size\n");
		return;
	}

	portid = NETLINK_CB(skb).portid;

	pr_info("eltex_netlink: received from %u: %.*s\n", portid, len, (char *)nlmsg_data(nlh));

	skb_out = nlmsg_new(sizeof(reply), GFP_KERNEL);

	if (!skb_out) {
		pr_err("eltex_netlink: allocation failed\n");
		return;
	}

	nlh = nlmsg_put(skb_out, 0, 0, NLMSG_DONE, sizeof(reply), 0);

	if (!nlh) {
		kfree_skb(skb_out);
		return;
	}

	NETLINK_CB(skb_out).dst_group = 0;

	memcpy(nlmsg_data(nlh), reply, sizeof(reply));

	res = nlmsg_unicast(nl_sk, skb_out, portid);

	if (res < 0)
		pr_err("eltex_netlink: send failed: %d\n", res);
	else
		pr_info("eltex_netlink: reply sent\n");
}

static struct netlink_kernel_cfg cfg = {.groups = 1, .input = hello_nl_recv_msg,};

static int __init hello_init(void)
{
	nl_sk = netlink_kernel_create(&init_net, NETLINK_USER, &cfg);

	if (!nl_sk) {
		pr_err("eltex_netlink: socket creation failed\n");
		return -ENOMEM;
	}

	pr_info("eltex_netlink: module loaded\n");
	return 0;
}

static void __exit hello_exit(void)
{
	netlink_kernel_release(nl_sk);
	pr_info("eltex_netlink: module unloaded\n");
}

module_init(hello_init);
module_exit(hello_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kalinin Ilya");
MODULE_DESCRIPTION("Eltex Netlink kernel module");
MODULE_VERSION("1.0");
