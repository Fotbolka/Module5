#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <linux/netlink.h>

#define NETLINK_USER 31
#define MAX_PAYLOAD 1024

int main(int argc, char *argv[])
{
	struct sockaddr_nl src_addr = {0};
	struct sockaddr_nl dest_addr = {0};
	struct nlmsghdr *nlh;
	struct iovec iov = {0};
	struct msghdr msg = {0};
	struct timeval timeout = {5, 0};

	int sock_fd;
	int result = EXIT_FAILURE;
	ssize_t received;

	const char *text = argc > 1 ? argv[1] : "Hello";
	size_t len = strlen(text) + 1;

	if (len > MAX_PAYLOAD) {
		fprintf(stderr, "Message is too long\n");
		return EXIT_FAILURE;
	}

	sock_fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_USER);

	if (sock_fd < 0) {
		perror("socket");
		return EXIT_FAILURE;
	}

	if (setsockopt(sock_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
		perror("setsockopt");
		close(sock_fd);
		return EXIT_FAILURE;
	}

	src_addr.nl_family = AF_NETLINK;
	src_addr.nl_pid = getpid();

	if (bind(sock_fd, (struct sockaddr *)&src_addr, sizeof(src_addr)) < 0) {
		perror("bind");
		close(sock_fd);
		return EXIT_FAILURE;
	}

	dest_addr.nl_family = AF_NETLINK;
	dest_addr.nl_pid = 0;
	dest_addr.nl_groups = 0;

	nlh = calloc(1, NLMSG_SPACE(MAX_PAYLOAD));

	if (!nlh) {
		perror("calloc");
		close(sock_fd);
		return EXIT_FAILURE;
	}

	nlh->nlmsg_len = NLMSG_LENGTH(len);
	nlh->nlmsg_pid = getpid();
	nlh->nlmsg_flags = 0;

	memcpy(NLMSG_DATA(nlh), text, len);

	iov.iov_base = nlh;
	iov.iov_len = nlh->nlmsg_len;

	msg.msg_name = &dest_addr;
	msg.msg_namelen = sizeof(dest_addr);
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;

	printf("Sending to kernel: %s\n", text);

	if (sendmsg(sock_fd, &msg, 0) < 0) {
		perror("sendmsg");
		goto cleanup;
	}

	printf("Waiting for reply...\n");

	iov.iov_len = NLMSG_SPACE(MAX_PAYLOAD);

	received = recvmsg(sock_fd, &msg, 0);

	if (received < 0) {
		perror("recvmsg");
		goto cleanup;
	}

	if ((msg.msg_flags & MSG_TRUNC) ||
		dest_addr.nl_pid != 0 ||
		!NLMSG_OK(nlh, received)) {
		fprintf(stderr, "Invalid reply\n");
		goto cleanup;
	}

	printf("Received from kernel: %.*s\n",
		(int)(nlh->nlmsg_len - NLMSG_HDRLEN),
		(char *)NLMSG_DATA(nlh));

	result = EXIT_SUCCESS;

cleanup:
	free(nlh);
	close(sock_fd);

	return result;
}
