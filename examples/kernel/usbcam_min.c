// SPDX-License-Identifier: GPL-2.0-only
/*
 * usbcam_min.c - a complete driver for a (fictional) USB webcam with a
 * vendor-specific protocol. Path of a frame:
 *
 *   camera -> bulk IN endpoint -> URB -> usbcam_complete() -> vb2 buffer -> DQBUF
 *
 * The camera itself is emulated by usbcam-gadget.c through FunctionFS.
 */
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/usb.h>
#include <linux/version.h>
#include <media/v4l2-common.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/videobuf2-v4l2.h>
#include <media/videobuf2-vmalloc.h>
#include "usbcam_proto.h"

#define USBCAM_URBS 4

struct usbcam_buf {
	struct vb2_v4l2_buffer vb;
	struct list_head list;
};

struct usbcam {
	struct usb_device *udev;
	struct usb_interface *intf;
	struct v4l2_device v4l2_dev;
	struct video_device vdev;
	struct v4l2_ctrl_handler ctrls;
	struct vb2_queue queue;
	struct mutex lock;		/* ioctls, queue and stream state */
	spinlock_t qlock;		/* bufs: shared with the URB completion */
	struct list_head bufs;

	unsigned int pipe;
	struct urb *urbs[USBCAM_URBS];
	struct usbcam_buf *cur;		/* frame being assembled (completion only) */
	size_t fill;
	u32 sequence;
};

/* ------------------------------------------------------------ USB side */

static int usbcam_request(struct usbcam *cam, u8 request, u16 value)
{
	/* usb_control_msg_send() bounces the buffer and checks short transfers. */
	return usb_control_msg_send(cam->udev, 0, request,
				    USB_DIR_OUT | USB_TYPE_VENDOR | USB_RECIP_INTERFACE, value,
				    cam->intf->cur_altsetting->desc.bInterfaceNumber, NULL, 0,
				    1000, GFP_KERNEL);
}

static struct usbcam_buf *usbcam_next(struct usbcam *cam)
{
	struct usbcam_buf *b;
	unsigned long flags;

	spin_lock_irqsave(&cam->qlock, flags);
	b = list_first_entry_or_null(&cam->bufs, struct usbcam_buf, list);
	if (b)
		list_del(&b->list);
	spin_unlock_irqrestore(&cam->qlock, flags);
	return b;
}

static void usbcam_finish(struct usbcam *cam, enum vb2_buffer_state state)
{
	if (!cam->cur)
		return;
	vb2_set_plane_payload(&cam->cur->vb.vb2_buf, 0, cam->fill);
	vb2_buffer_done(&cam->cur->vb.vb2_buf, state);
	cam->cur = NULL;
}

/* Never trust the device: every length and every flag is checked. */
static void usbcam_parse(struct usbcam *cam, const u8 *data, size_t len)
{
	const struct usbcam_header *h = (const void *)data;
	size_t n;

	if (len < sizeof(*h) || le16_to_cpu(h->magic) != USBCAM_MAGIC)
		return;
	data += sizeof(*h);
	len -= sizeof(*h);
	if (h->flags & USBCAM_SOF) {
		usbcam_finish(cam, VB2_BUF_STATE_ERROR);	/* the previous EOF was lost */
		cam->sequence++;
		cam->cur = usbcam_next(cam);	/* NULL: user space is late, drop the frame */
		cam->fill = 0;
		if (cam->cur) {
			cam->cur->vb.sequence = cam->sequence;
			cam->cur->vb.field = V4L2_FIELD_NONE;
			cam->cur->vb.vb2_buf.timestamp = ktime_get_ns();
		}
	}
	if (!cam->cur)
		return;
	n = min_t(size_t, len, USBCAM_FRAME - cam->fill);
	memcpy(vb2_plane_vaddr(&cam->cur->vb.vb2_buf, 0) + cam->fill, data, n);
	cam->fill += n;
	if (h->flags & USBCAM_EOF)
		usbcam_finish(cam, cam->fill == USBCAM_FRAME ? VB2_BUF_STATE_DONE : VB2_BUF_STATE_ERROR);
}

/* Interrupt or softirq context: no sleeping, GFP_ATOMIC only. */
static void usbcam_complete(struct urb *urb)
{
	struct usbcam *cam = urb->context;

	switch (urb->status) {
	case 0:
		usbcam_parse(cam, urb->transfer_buffer, urb->actual_length);
		break;
	case -ENOENT:		/* usb_kill_urb() */
	case -ECONNRESET:	/* usb_unlink_urb() */
	case -ESHUTDOWN:	/* device removed */
	case -EPROTO:		/* often the first sign of a removal */
		return;
	default:
		dev_warn_ratelimited(&cam->intf->dev, "URB status %d\n", urb->status);
	}
	/* Resubmit at once, so that the host always has a buffer for the camera. */
	if (usb_submit_urb(urb, GFP_ATOMIC))
		dev_warn_ratelimited(&cam->intf->dev, "cannot resubmit URB\n");
}

static void usbcam_free_urbs(struct usbcam *cam)
{
	int i;

	for (i = 0; i < USBCAM_URBS; i++) {
		struct urb *u = cam->urbs[i];

		if (!u)
			continue;
		usb_kill_urb(u);	/* waits for the completion handler */
		usb_free_coherent(cam->udev, USBCAM_XFER, u->transfer_buffer, u->transfer_dma);
		usb_free_urb(u);
		cam->urbs[i] = NULL;
	}
}

static int usbcam_alloc_urbs(struct usbcam *cam)
{
	int i;

	for (i = 0; i < USBCAM_URBS; i++) {
		struct urb *u = usb_alloc_urb(0, GFP_KERNEL);
		void *buf;

		if (!u)
			return -ENOMEM;
		buf = usb_alloc_coherent(cam->udev, USBCAM_XFER, GFP_KERNEL, &u->transfer_dma);
		if (!buf) {
			usb_free_urb(u);
			return -ENOMEM;
		}
		usb_fill_bulk_urb(u, cam->udev, cam->pipe, buf, USBCAM_XFER, usbcam_complete, cam);
		u->transfer_flags |= URB_NO_TRANSFER_DMA_MAP;
		cam->urbs[i] = u;
	}
	return 0;
}

/* ------------------------------------------------------------ videobuf2 */

static int usbcam_queue_setup(struct vb2_queue *q, unsigned int *nbufs, unsigned int *nplanes,
			      unsigned int sizes[], struct device *alloc_devs[])
{
	if (*nplanes)
		return sizes[0] < USBCAM_FRAME ? -EINVAL : 0;
	*nplanes = 1;
	sizes[0] = USBCAM_FRAME;
	return 0;
}

static int usbcam_buf_prepare(struct vb2_buffer *vb)
{
	return vb2_plane_size(vb, 0) < USBCAM_FRAME ? -EINVAL : 0;
}

static void usbcam_buf_queue(struct vb2_buffer *vb)
{
	struct usbcam *cam = vb2_get_drv_priv(vb->vb2_queue);
	struct usbcam_buf *b = container_of(to_vb2_v4l2_buffer(vb), struct usbcam_buf, vb);
	unsigned long flags;

	spin_lock_irqsave(&cam->qlock, flags);
	list_add_tail(&b->list, &cam->bufs);
	spin_unlock_irqrestore(&cam->qlock, flags);
}

static void usbcam_return_all(struct usbcam *cam, enum vb2_buffer_state state)
{
	struct usbcam_buf *b;

	usbcam_finish(cam, state);
	while ((b = usbcam_next(cam)))
		vb2_buffer_done(&b->vb.vb2_buf, state);
}

static int usbcam_start(struct vb2_queue *q, unsigned int count)
{
	struct usbcam *cam = vb2_get_drv_priv(q);
	int i, ret;

	cam->sequence = (u32)-1;
	ret = usbcam_alloc_urbs(cam);
	for (i = 0; !ret && i < USBCAM_URBS; i++)
		ret = usb_submit_urb(cam->urbs[i], GFP_KERNEL);
	if (!ret)
		ret = usbcam_request(cam, USBCAM_REQ_STREAM, 1);
	if (ret) {
		usbcam_free_urbs(cam);
		usbcam_return_all(cam, VB2_BUF_STATE_QUEUED);
	}
	return ret;
}

static void usbcam_stop(struct vb2_queue *q)
{
	struct usbcam *cam = vb2_get_drv_priv(q);

	usbcam_request(cam, USBCAM_REQ_STREAM, 0);	/* fails after an unplug: harmless */
	usbcam_free_urbs(cam);
	usbcam_return_all(cam, VB2_BUF_STATE_ERROR);
}

static const struct vb2_ops usbcam_qops = {
	.queue_setup = usbcam_queue_setup,
	.buf_prepare = usbcam_buf_prepare,
	.buf_queue = usbcam_buf_queue,
	.start_streaming = usbcam_start,
	.stop_streaming = usbcam_stop,
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 13, 0)
	.wait_prepare = vb2_ops_wait_prepare,
	.wait_finish = vb2_ops_wait_finish,
#endif
};

/* ------------------------------------------------------------ V4L2 side */

static int usbcam_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct usbcam *cam = container_of(ctrl->handler, struct usbcam, ctrls);

	return usbcam_request(cam, USBCAM_REQ_BRIGHTNESS, ctrl->val);
}

static const struct v4l2_ctrl_ops usbcam_ctrl_ops = { .s_ctrl = usbcam_s_ctrl };

static int usbcam_querycap(struct file *f, void *priv, struct v4l2_capability *cap)
{
	struct usbcam *cam = video_drvdata(f);

	strscpy(cap->driver, KBUILD_MODNAME, sizeof(cap->driver));
	strscpy(cap->card, cam->vdev.name, sizeof(cap->card));
	usb_make_path(cam->udev, cap->bus_info, sizeof(cap->bus_info));
	return 0;
}

static int usbcam_enum_fmt(struct file *f, void *priv, struct v4l2_fmtdesc *d)
{
	if (d->index)
		return -EINVAL;
	d->pixelformat = V4L2_PIX_FMT_YUYV;
	return 0;
}

static int usbcam_fmt(struct file *f, void *priv, struct v4l2_format *fmt)
{
	fmt->fmt.pix = (struct v4l2_pix_format) {
		.width = USBCAM_W, .height = USBCAM_H, .pixelformat = V4L2_PIX_FMT_YUYV,
		.field = V4L2_FIELD_NONE, .bytesperline = USBCAM_W * 2,
		.sizeimage = USBCAM_FRAME, .colorspace = V4L2_COLORSPACE_SRGB,
	};
	return 0;
}

static int usbcam_enum_input(struct file *f, void *priv, struct v4l2_input *in)
{
	if (in->index)
		return -EINVAL;
	in->type = V4L2_INPUT_TYPE_CAMERA;
	strscpy(in->name, "Camera", sizeof(in->name));
	return 0;
}

static int usbcam_g_input(struct file *f, void *priv, unsigned int *i)
{
	*i = 0;
	return 0;
}

static int usbcam_s_input(struct file *f, void *priv, unsigned int i)
{
	return i ? -EINVAL : 0;
}

static int usbcam_enum_sizes(struct file *f, void *priv, struct v4l2_frmsizeenum *s)
{
	if (s->index || s->pixel_format != V4L2_PIX_FMT_YUYV)
		return -EINVAL;
	s->type = V4L2_FRMSIZE_TYPE_DISCRETE;
	s->discrete.width = USBCAM_W;
	s->discrete.height = USBCAM_H;
	return 0;
}

static const struct v4l2_ioctl_ops usbcam_ioctls = {
	.vidioc_querycap = usbcam_querycap,
	.vidioc_enum_fmt_vid_cap = usbcam_enum_fmt,
	.vidioc_g_fmt_vid_cap = usbcam_fmt,
	.vidioc_s_fmt_vid_cap = usbcam_fmt,
	.vidioc_try_fmt_vid_cap = usbcam_fmt,
	.vidioc_enum_input = usbcam_enum_input,
	.vidioc_g_input = usbcam_g_input,
	.vidioc_s_input = usbcam_s_input,
	.vidioc_enum_framesizes = usbcam_enum_sizes,
	.vidioc_reqbufs = vb2_ioctl_reqbufs,
	.vidioc_create_bufs = vb2_ioctl_create_bufs,
	.vidioc_prepare_buf = vb2_ioctl_prepare_buf,
	.vidioc_querybuf = vb2_ioctl_querybuf,
	.vidioc_qbuf = vb2_ioctl_qbuf,
	.vidioc_dqbuf = vb2_ioctl_dqbuf,
	.vidioc_expbuf = vb2_ioctl_expbuf,
	.vidioc_streamon = vb2_ioctl_streamon,
	.vidioc_streamoff = vb2_ioctl_streamoff,
	.vidioc_subscribe_event = v4l2_ctrl_subscribe_event,
	.vidioc_unsubscribe_event = v4l2_event_unsubscribe,
};

static const struct v4l2_file_operations usbcam_fops = {
	.owner = THIS_MODULE,
	.open = v4l2_fh_open,
	.release = vb2_fop_release,
	.read = vb2_fop_read,
	.poll = vb2_fop_poll,
	.mmap = vb2_fop_mmap,
	.unlocked_ioctl = video_ioctl2,
};

/* ------------------------------------------------------------ life cycle */

/* Called when the last user is gone, possibly long after the unplug. */
static void usbcam_release(struct v4l2_device *v4l2_dev)
{
	struct usbcam *cam = container_of(v4l2_dev, struct usbcam, v4l2_dev);

	v4l2_ctrl_handler_free(&cam->ctrls);
	v4l2_device_unregister(&cam->v4l2_dev);
	usb_put_dev(cam->udev);
	kfree(cam);
}

static int usbcam_probe(struct usb_interface *intf, const struct usb_device_id *id)
{
	struct usb_endpoint_descriptor *in;
	struct usbcam *cam;
	struct vb2_queue *q;
	int ret;

	/* The core matched the IDs; the endpoints must still be verified. */
	ret = usb_find_common_endpoints(intf->cur_altsetting, &in, NULL, NULL, NULL);
	if (ret)
		return dev_err_probe(&intf->dev, ret, "no bulk IN endpoint\n");
	cam = kzalloc(sizeof(*cam), GFP_KERNEL);
	if (!cam)
		return -ENOMEM;
	cam->udev = usb_get_dev(interface_to_usbdev(intf));
	cam->intf = intf;
	cam->pipe = usb_rcvbulkpipe(cam->udev, usb_endpoint_num(in));
	mutex_init(&cam->lock);
	spin_lock_init(&cam->qlock);
	INIT_LIST_HEAD(&cam->bufs);

	ret = v4l2_device_register(&intf->dev, &cam->v4l2_dev);
	if (ret)
		goto err_free;
	v4l2_ctrl_handler_init(&cam->ctrls, 1);
	v4l2_ctrl_new_std(&cam->ctrls, &usbcam_ctrl_ops, V4L2_CID_BRIGHTNESS, 0, 255, 1, 0);
	ret = cam->ctrls.error;
	if (ret)
		goto err_v4l2;
	cam->v4l2_dev.ctrl_handler = &cam->ctrls;
	cam->v4l2_dev.release = usbcam_release;

	q = &cam->queue;
	q->type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	q->io_modes = VB2_MMAP | VB2_USERPTR | VB2_DMABUF | VB2_READ;
	q->drv_priv = cam;
	q->buf_struct_size = sizeof(struct usbcam_buf);
	q->ops = &usbcam_qops;
	q->mem_ops = &vb2_vmalloc_memops;
	q->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
	q->lock = &cam->lock;
	q->dev = &intf->dev;
	ret = vb2_queue_init(q);
	if (ret)
		goto err_v4l2;

	strscpy(cam->vdev.name, cam->udev->product ?: "USB camera", sizeof(cam->vdev.name));
	cam->vdev.v4l2_dev = &cam->v4l2_dev;
	cam->vdev.fops = &usbcam_fops;
	cam->vdev.ioctl_ops = &usbcam_ioctls;
	cam->vdev.device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING | V4L2_CAP_READWRITE;
	cam->vdev.release = video_device_release_empty;	/* memory belongs to usbcam_release() */
	cam->vdev.queue = q;
	cam->vdev.lock = &cam->lock;
	video_set_drvdata(&cam->vdev, cam);
	usb_set_intfdata(intf, cam);
	ret = video_register_device(&cam->vdev, VFL_TYPE_VIDEO, -1);
	if (ret)
		goto err_v4l2;
	dev_info(&intf->dev, "%s registered as %s\n", cam->vdev.name,
		 video_device_node_name(&cam->vdev));
	return 0;

err_v4l2:
	v4l2_ctrl_handler_free(&cam->ctrls);
	v4l2_device_unregister(&cam->v4l2_dev);
err_free:
	usb_put_dev(cam->udev);
	kfree(cam);
	return ret;
}

static void usbcam_disconnect(struct usb_interface *intf)
{
	struct usbcam *cam = usb_get_intfdata(intf);

	vb2_video_unregister_device(&cam->vdev);	/* stops streaming, wakes up readers */
	v4l2_device_disconnect(&cam->v4l2_dev);
	v4l2_device_put(&cam->v4l2_dev);		/* open files still hold references */
}

static const struct usb_device_id usbcam_ids[] = {
	{ USB_DEVICE(USBCAM_VID, USBCAM_PID) },
	{ }
};
MODULE_DEVICE_TABLE(usb, usbcam_ids);	/* udev loads the module on hotplug */

static struct usb_driver usbcam_driver = {
	.name = KBUILD_MODNAME,
	.id_table = usbcam_ids,
	.probe = usbcam_probe,
	.disconnect = usbcam_disconnect,
};
module_usb_driver(usbcam_driver);

MODULE_DESCRIPTION("Minimal USB webcam driver");
MODULE_AUTHOR("Linux video and graphics stack book");
MODULE_LICENSE("GPL");
