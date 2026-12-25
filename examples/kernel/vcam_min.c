// SPDX-License-Identifier: GPL-2.0-only
/*
 * vcam_min.c - the smallest useful V4L2 capture driver: one /dev/videoN node,
 * one format (YUYV 640x480 at 30 fps), one control, frames made by a kernel
 * thread. It shows the three objects every camera driver has:
 *
 *   v4l2_device  the parent object
 *   video_device the character device and its ioctl table
 *   vb2_queue    the buffer queue (MMAP, USERPTR, DMABUF, read)
 */
#include <linux/freezer.h>
#include <linux/hrtimer.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/version.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/videobuf2-v4l2.h>
#include <media/videobuf2-vmalloc.h>

#define VC_W 640
#define VC_H 480
#define VC_SIZE (VC_W * VC_H * 2)

struct vcam_buf {
	struct vb2_v4l2_buffer vb;	/* must be the first member */
	struct list_head list;
};

struct vcam {
	struct v4l2_device v4l2_dev;
	struct video_device vdev;
	struct v4l2_ctrl_handler ctrls;
	struct v4l2_ctrl *brightness;
	struct vb2_queue queue;
	struct mutex lock;		/* serializes the ioctls and the queue */
	spinlock_t qlock;		/* protects the list of queued buffers */
	struct list_head bufs;
	struct task_struct *thread;
	u32 seq;
};

/* ---- videobuf2: buffer life cycle ---- */

static int vcam_queue_setup(struct vb2_queue *q, unsigned int *nbufs, unsigned int *nplanes,
			    unsigned int sizes[], struct device *alloc_devs[])
{
	if (*nplanes)
		return sizes[0] < VC_SIZE ? -EINVAL : 0;
	*nplanes = 1;
	sizes[0] = VC_SIZE;
	return 0;
}

static int vcam_buf_prepare(struct vb2_buffer *vb)
{
	if (vb2_plane_size(vb, 0) < VC_SIZE)
		return -EINVAL;
	vb2_set_plane_payload(vb, 0, VC_SIZE);
	return 0;
}

static void vcam_buf_queue(struct vb2_buffer *vb)
{
	struct vcam *vc = vb2_get_drv_priv(vb->vb2_queue);
	struct vcam_buf *b = container_of(to_vb2_v4l2_buffer(vb), struct vcam_buf, vb);
	unsigned long flags;

	spin_lock_irqsave(&vc->qlock, flags);
	list_add_tail(&b->list, &vc->bufs);
	spin_unlock_irqrestore(&vc->qlock, flags);
}

static struct vcam_buf *vcam_next(struct vcam *vc)
{
	struct vcam_buf *b;
	unsigned long flags;

	spin_lock_irqsave(&vc->qlock, flags);
	b = list_first_entry_or_null(&vc->bufs, struct vcam_buf, list);
	if (b)
		list_del(&b->list);
	spin_unlock_irqrestore(&vc->qlock, flags);
	return b;
}

static void vcam_fill(struct vcam *vc, u8 *p)
{
	u8 bias = v4l2_ctrl_g_ctrl(vc->brightness);
	int x, y;

	for (y = 0; y < VC_H; y++)
		for (x = 0; x < VC_W; x++) {
			*p++ = x + y + vc->seq * 4 + bias;	/* Y */
			*p++ = x & 1 ? y / 2 : x / 3;		/* Cr, Cb */
		}
}

static int vcam_thread(void *data)
{
	struct vcam *vc = data;
	ktime_t next = ktime_get();

	set_freezable();
	while (!kthread_should_stop()) {
		struct vcam_buf *b = vcam_next(vc);

		if (b) {
			vcam_fill(vc, vb2_plane_vaddr(&b->vb.vb2_buf, 0));
			b->vb.sequence = vc->seq;
			b->vb.field = V4L2_FIELD_NONE;
			b->vb.vb2_buf.timestamp = ktime_get_ns();
			/* Hand the frame to user space: DQBUF and poll() wake up. */
			vb2_buffer_done(&b->vb.vb2_buf, VB2_BUF_STATE_DONE);
		}
		vc->seq++;	/* counts dropped frames too, as real hardware does */
		/* Absolute deadlines: a relative sleep of 33 ms gives only 25 fps. */
		next = ktime_add_ns(next, NSEC_PER_SEC / 30);
		set_current_state(TASK_INTERRUPTIBLE);
		if (!kthread_should_stop())
			schedule_hrtimeout(&next, HRTIMER_MODE_ABS);
		__set_current_state(TASK_RUNNING);
		try_to_freeze();
	}
	return 0;
}

static void vcam_return_all(struct vcam *vc, enum vb2_buffer_state state)
{
	struct vcam_buf *b;

	while ((b = vcam_next(vc)))
		vb2_buffer_done(&b->vb.vb2_buf, state);
}

static int vcam_start(struct vb2_queue *q, unsigned int count)
{
	struct vcam *vc = vb2_get_drv_priv(q);

	vc->seq = 0;
	vc->thread = kthread_run(vcam_thread, vc, "vcam_min");
	if (IS_ERR(vc->thread)) {
		vcam_return_all(vc, VB2_BUF_STATE_QUEUED);
		return PTR_ERR(vc->thread);
	}
	return 0;
}

static void vcam_stop(struct vb2_queue *q)
{
	struct vcam *vc = vb2_get_drv_priv(q);

	kthread_stop(vc->thread);
	vcam_return_all(vc, VB2_BUF_STATE_ERROR);	/* vb2 requires every buffer back */
}

static const struct vb2_ops vcam_qops = {
	.queue_setup = vcam_queue_setup,
	.buf_prepare = vcam_buf_prepare,
	.buf_queue = vcam_buf_queue,
	.start_streaming = vcam_start,
	.stop_streaming = vcam_stop,
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 13, 0)
	.wait_prepare = vb2_ops_wait_prepare,
	.wait_finish = vb2_ops_wait_finish,
#endif
};

/* ---- V4L2 ioctls ---- */

static int vcam_querycap(struct file *f, void *priv, struct v4l2_capability *cap)
{
	strscpy(cap->driver, KBUILD_MODNAME, sizeof(cap->driver));
	strscpy(cap->card, "Minimal Virtual Camera", sizeof(cap->card));
	return 0;	/* the core fills bus_info and the capabilities */
}

static int vcam_enum_fmt(struct file *f, void *priv, struct v4l2_fmtdesc *d)
{
	if (d->index)
		return -EINVAL;
	d->pixelformat = V4L2_PIX_FMT_YUYV;
	return 0;
}

/* Used for G_FMT, S_FMT and TRY_FMT: this camera has a single mode. */
static int vcam_fmt(struct file *f, void *priv, struct v4l2_format *fmt)
{
	struct v4l2_pix_format *p = &fmt->fmt.pix;

	p->width = VC_W;
	p->height = VC_H;
	p->pixelformat = V4L2_PIX_FMT_YUYV;
	p->field = V4L2_FIELD_NONE;
	p->bytesperline = VC_W * 2;
	p->sizeimage = VC_SIZE;
	p->colorspace = V4L2_COLORSPACE_SRGB;
	p->ycbcr_enc = V4L2_YCBCR_ENC_DEFAULT;
	p->quantization = V4L2_QUANTIZATION_DEFAULT;
	p->xfer_func = V4L2_XFER_FUNC_DEFAULT;
	return 0;
}

static int vcam_enum_input(struct file *f, void *priv, struct v4l2_input *in)
{
	if (in->index)
		return -EINVAL;
	in->type = V4L2_INPUT_TYPE_CAMERA;
	strscpy(in->name, "Generator", sizeof(in->name));
	return 0;
}

static int vcam_g_input(struct file *f, void *priv, unsigned int *i)
{
	*i = 0;
	return 0;
}

static int vcam_s_input(struct file *f, void *priv, unsigned int i)
{
	return i ? -EINVAL : 0;
}

static int vcam_enum_sizes(struct file *f, void *priv, struct v4l2_frmsizeenum *s)
{
	if (s->index || s->pixel_format != V4L2_PIX_FMT_YUYV)
		return -EINVAL;
	s->type = V4L2_FRMSIZE_TYPE_DISCRETE;
	s->discrete.width = VC_W;
	s->discrete.height = VC_H;
	return 0;
}

static int vcam_enum_intervals(struct file *f, void *priv, struct v4l2_frmivalenum *i)
{
	if (i->index || i->pixel_format != V4L2_PIX_FMT_YUYV || i->width != VC_W ||
	    i->height != VC_H)
		return -EINVAL;
	i->type = V4L2_FRMIVAL_TYPE_DISCRETE;
	i->discrete.numerator = 1;
	i->discrete.denominator = 30;
	return 0;
}

static int vcam_parm(struct file *f, void *priv, struct v4l2_streamparm *p)
{
	if (p->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return -EINVAL;
	p->parm.capture.capability = V4L2_CAP_TIMEPERFRAME;
	p->parm.capture.timeperframe.numerator = 1;
	p->parm.capture.timeperframe.denominator = 30;
	p->parm.capture.readbuffers = 2;
	return 0;
}

static const struct v4l2_ioctl_ops vcam_ioctls = {
	.vidioc_querycap = vcam_querycap,
	.vidioc_enum_fmt_vid_cap = vcam_enum_fmt,
	.vidioc_g_fmt_vid_cap = vcam_fmt,
	.vidioc_s_fmt_vid_cap = vcam_fmt,
	.vidioc_try_fmt_vid_cap = vcam_fmt,
	.vidioc_enum_input = vcam_enum_input,
	.vidioc_g_input = vcam_g_input,
	.vidioc_s_input = vcam_s_input,
	.vidioc_enum_framesizes = vcam_enum_sizes,
	.vidioc_enum_frameintervals = vcam_enum_intervals,
	.vidioc_g_parm = vcam_parm,
	.vidioc_s_parm = vcam_parm,
	/* videobuf2 implements the whole buffer API */
	.vidioc_reqbufs = vb2_ioctl_reqbufs,
	.vidioc_create_bufs = vb2_ioctl_create_bufs,
	.vidioc_prepare_buf = vb2_ioctl_prepare_buf,
	.vidioc_querybuf = vb2_ioctl_querybuf,
	.vidioc_qbuf = vb2_ioctl_qbuf,
	.vidioc_dqbuf = vb2_ioctl_dqbuf,
	.vidioc_expbuf = vb2_ioctl_expbuf,
	.vidioc_streamon = vb2_ioctl_streamon,
	.vidioc_streamoff = vb2_ioctl_streamoff,
	.vidioc_log_status = v4l2_ctrl_log_status,
	.vidioc_subscribe_event = v4l2_ctrl_subscribe_event,
	.vidioc_unsubscribe_event = v4l2_event_unsubscribe,
};

static const struct v4l2_file_operations vcam_fops = {
	.owner = THIS_MODULE,
	.open = v4l2_fh_open,
	.release = vb2_fop_release,
	.read = vb2_fop_read,
	.poll = vb2_fop_poll,
	.mmap = vb2_fop_mmap,
	.unlocked_ioctl = video_ioctl2,
};

/* ---- module ---- */

static struct vcam *vcam;
static struct platform_device *pdev;

static int __init vcam_init(void)
{
	struct vb2_queue *q;
	int ret;

	pdev = platform_device_register_simple(KBUILD_MODNAME, -1, NULL, 0);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	vcam = kzalloc(sizeof(*vcam), GFP_KERNEL);
	if (!vcam) {
		ret = -ENOMEM;
		goto err_pdev;
	}
	mutex_init(&vcam->lock);
	spin_lock_init(&vcam->qlock);
	INIT_LIST_HEAD(&vcam->bufs);
	/*
	 * Without a name, v4l2_device_register() reads dev->driver->name, and this
	 * device has no bound driver: that would be a NULL pointer dereference.
	 */
	strscpy(vcam->v4l2_dev.name, KBUILD_MODNAME, sizeof(vcam->v4l2_dev.name));
	ret = v4l2_device_register(&pdev->dev, &vcam->v4l2_dev);
	if (ret)
		goto err_free;

	v4l2_ctrl_handler_init(&vcam->ctrls, 1);
	vcam->brightness = v4l2_ctrl_new_std(&vcam->ctrls, NULL, V4L2_CID_BRIGHTNESS, 0, 255, 1, 0);
	ret = vcam->ctrls.error;
	if (ret)
		goto err_ctrl;
	vcam->v4l2_dev.ctrl_handler = &vcam->ctrls;

	q = &vcam->queue;
	q->type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	q->io_modes = VB2_MMAP | VB2_USERPTR | VB2_DMABUF | VB2_READ;
	q->drv_priv = vcam;
	q->buf_struct_size = sizeof(struct vcam_buf);
	q->ops = &vcam_qops;
	q->mem_ops = &vb2_vmalloc_memops;
	q->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
	q->lock = &vcam->lock;
	q->dev = &pdev->dev;
	ret = vb2_queue_init(q);
	if (ret)
		goto err_ctrl;

	strscpy(vcam->vdev.name, "vcam_min", sizeof(vcam->vdev.name));
	vcam->vdev.v4l2_dev = &vcam->v4l2_dev;
	vcam->vdev.fops = &vcam_fops;
	vcam->vdev.ioctl_ops = &vcam_ioctls;
	vcam->vdev.device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING | V4L2_CAP_READWRITE;
	vcam->vdev.release = video_device_release_empty;
	vcam->vdev.queue = q;
	vcam->vdev.lock = &vcam->lock;
	video_set_drvdata(&vcam->vdev, vcam);
	/* Last step: from here, user space can open the node. */
	ret = video_register_device(&vcam->vdev, VFL_TYPE_VIDEO, -1);
	if (ret)
		goto err_ctrl;
	v4l2_info(&vcam->v4l2_dev, "registered as %s\n", video_device_node_name(&vcam->vdev));
	return 0;

err_ctrl:
	v4l2_ctrl_handler_free(&vcam->ctrls);
	v4l2_device_unregister(&vcam->v4l2_dev);
err_free:
	kfree(vcam);
err_pdev:
	platform_device_unregister(pdev);
	return ret;
}

static void __exit vcam_exit(void)
{
	vb2_video_unregister_device(&vcam->vdev);
	v4l2_ctrl_handler_free(&vcam->ctrls);
	v4l2_device_unregister(&vcam->v4l2_dev);
	kfree(vcam);
	platform_device_unregister(pdev);
}

module_init(vcam_init);
module_exit(vcam_exit);
MODULE_DESCRIPTION("Minimal V4L2 capture driver");
MODULE_AUTHOR("Linux video and graphics stack book");
MODULE_LICENSE("GPL");
