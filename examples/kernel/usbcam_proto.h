/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
/* usbcam_proto.h - wire protocol shared by the driver and the emulated camera. */
#ifndef USBCAM_PROTO_H
#define USBCAM_PROTO_H
#include <linux/types.h>

#define USBCAM_VID 0x1209	/* pid.codes: product 0x0001 is reserved for tests */
#define USBCAM_PID 0x0001
#define USBCAM_W 320
#define USBCAM_H 240
#define USBCAM_FRAME (USBCAM_W * USBCAM_H * 2)	/* YUYV */
#define USBCAM_XFER 16384			/* one bulk transfer, header included */

/* Vendor requests, host to interface (bmRequestType 0x41) */
#define USBCAM_REQ_STREAM 1		/* wValue: 1 = start, 0 = stop */
#define USBCAM_REQ_BRIGHTNESS 2		/* wValue: 0..255 */

#define USBCAM_MAGIC 0x434d
#define USBCAM_SOF 0x01			/* first transfer of a frame */
#define USBCAM_EOF 0x02			/* last transfer of a frame */

struct usbcam_header {			/* at the start of each transfer */
	__le16 magic;
	__u8 flags;
	__u8 reserved;
	__le32 frame;			/* frame counter of the camera */
} __attribute__((packed));
#endif
