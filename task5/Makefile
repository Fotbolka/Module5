obj-m += netlink_kernel.o

KDIR := /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

.PHONY: all clean

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules
	gcc -Wall -Wextra -O2 netlink_user.c -o netlink_user

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	rm -f netlink_user
