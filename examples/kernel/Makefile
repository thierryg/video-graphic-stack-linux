# make            build the modules for the running kernel, and the gadget program
# make KDIR=...   build for another kernel tree
KDIR ?= /lib/modules/$(shell uname -r)/build
obj-m := vcam_min.o usbcam_min.o vdisp_min.o panel_min.o

all: usbcam-gadget
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules
usbcam-gadget: usbcam-gadget.c usbcam_proto.h
	$(CC) -O2 -Wall -Wextra -o $@ $< -pthread
clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
	rm -f usbcam-gadget
.PHONY: all clean
