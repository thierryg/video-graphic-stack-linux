/* usbcam-gadget.c - the "firmware" of the fictional webcam of usbcam_min.c,
 * in user space, on top of FunctionFS. gadget-setup.sh creates the gadget.
 *
 *   ./usbcam-gadget /dev/ffs-cam
 */
#include <asm/byteorder.h>
#include <endian.h>
#include <fcntl.h>
#include <linux/usb/ch9.h>
#include <linux/usb/functionfs.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "usbcam_proto.h"

struct speed_descs {
	struct usb_interface_descriptor intf;
	struct usb_endpoint_descriptor_no_audio ep;
} __attribute__((packed));

#define DESCS(maxpacket) {						\
	.intf = { .bLength = sizeof(struct usb_interface_descriptor),	\
		  .bDescriptorType = USB_DT_INTERFACE, .bNumEndpoints = 1, \
		  .bInterfaceClass = USB_CLASS_VENDOR_SPEC, .iInterface = 1 }, \
	.ep = { .bLength = sizeof(struct usb_endpoint_descriptor_no_audio), \
		.bDescriptorType = USB_DT_ENDPOINT, .bEndpointAddress = 1 | USB_DIR_IN, \
		.bmAttributes = USB_ENDPOINT_XFER_BULK, .wMaxPacketSize = __constant_cpu_to_le16(maxpacket) } }

static const struct {
	struct usb_functionfs_descs_head_v2 head;
	__le32 fs_count, hs_count;
	struct speed_descs fs, hs;
} __attribute__((packed)) descriptors = {
	.head = { .magic = __constant_cpu_to_le32(FUNCTIONFS_DESCRIPTORS_MAGIC_V2),
		  .length = __constant_cpu_to_le32(sizeof(descriptors)),
		  .flags = __constant_cpu_to_le32(FUNCTIONFS_HAS_FS_DESC | FUNCTIONFS_HAS_HS_DESC) },
	.fs_count = __constant_cpu_to_le32(2), .hs_count = __constant_cpu_to_le32(2),
	.fs = DESCS(64), .hs = DESCS(512),
};

static const struct {
	struct usb_functionfs_strings_head head;
	__le16 lang;
	char name[13];
} __attribute__((packed)) strings = {
	.head = { .magic = __constant_cpu_to_le32(FUNCTIONFS_STRINGS_MAGIC), .length = __constant_cpu_to_le32(sizeof(strings)),
		  .str_count = __constant_cpu_to_le32(1), .lang_count = __constant_cpu_to_le32(1) },
	.lang = __constant_cpu_to_le16(0x0409), .name = "Video stream",
};

static volatile int streaming, brightness;
static int ep_in;

static void *sensor(void *arg)
{
	static unsigned char frame[USBCAM_FRAME], xfer[USBCAM_XFER];
	struct usbcam_header *h = (void *)xfer;
	struct timespec next;

	(void)arg;
	clock_gettime(CLOCK_MONOTONIC, &next);
	for (unsigned int n = 0;; n++) {
		if (streaming) {
			for (int y = 0; y < USBCAM_H; y++)
				for (int x = 0; x < USBCAM_W; x++) {
					frame[(y * USBCAM_W + x) * 2] = 16 + (x + n * 2) % 160 + brightness / 4;
					frame[(y * USBCAM_W + x) * 2 + 1] = x & 1 ? 90 : 160;
				}
			for (size_t off = 0; off < sizeof(frame) && streaming;) {
				size_t len = sizeof(frame) - off, room = sizeof(xfer) - sizeof(*h);

				if (len > room)
					len = room;
				h->magic = htole16(USBCAM_MAGIC);
				h->flags = (off ? 0 : USBCAM_SOF) |
					   (off + len == sizeof(frame) ? USBCAM_EOF : 0);
				h->frame = htole32(n);
				memcpy(xfer + sizeof(*h), frame + off, len);
				/* The last transfer ends with a short packet, which completes
				 * the host's URB. If its size were a multiple of 512, a
				 * zero-length packet would be necessary. */
				if (write(ep_in, xfer, sizeof(*h) + len) < 0)
					break;
				off += len;
			}
		}
		next.tv_nsec += 1000000000 / 30;
		if (next.tv_nsec >= 1000000000) {
			next.tv_nsec -= 1000000000;
			next.tv_sec++;
		}
		clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
	}
	return NULL;
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "/dev/ffs-cam";
	struct usb_functionfs_event ev;
	char path[256];
	pthread_t t;

	snprintf(path, sizeof(path), "%s/ep0", dir);
	int ep0 = open(path, O_RDWR);

	if (ep0 < 0 || write(ep0, &descriptors, sizeof(descriptors)) < 0 ||
	    write(ep0, &strings, sizeof(strings)) < 0) {
		perror(path);
		return 1;
	}
	snprintf(path, sizeof(path), "%s/ep1", dir);	/* exists once the descriptors are accepted */
	ep_in = open(path, O_RDWR);
	if (ep_in < 0) {
		perror(path);
		return 1;
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	puts("gadget ready");
	pthread_create(&t, NULL, sensor, NULL);
	while (read(ep0, &ev, sizeof(ev)) == sizeof(ev)) {
		const struct usb_ctrlrequest *rq = &ev.u.setup;

		switch (ev.type) {
		case FUNCTIONFS_DISABLE:
		case FUNCTIONFS_UNBIND:
			streaming = 0;
			break;
		case FUNCTIONFS_SETUP:
			if (rq->bRequestType & USB_DIR_IN) {
				(void)!write(ep0, NULL, 0);	/* wrong direction: stall */
				break;
			}
			if (rq->bRequest == USBCAM_REQ_STREAM) {
				streaming = le16toh(rq->wValue);
				printf("stream %s\n", streaming ? "on" : "off");
			} else if (rq->bRequest == USBCAM_REQ_BRIGHTNESS) {
				brightness = le16toh(rq->wValue);
				printf("brightness %d\n", brightness);
			}
			(void)!read(ep0, NULL, 0);		/* acknowledge: status stage */
			break;
		}
	}
	return 0;
}
