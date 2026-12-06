/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for everything drivers/media/platform/atmel/atmel-isi.c
** uses.  All the kernel headers the driver includes are empty files in
** shim/ (linux/*, media/*); this header supplies the definitions and is
** included by the test before the driver .c.  V4L2 UAPI types come from
** the system's <linux/videodev2.h> and <linux/v4l2-subdev.h>
** (linux-libc-dev), which are userspace headers.
**
** Hooks the test harness (isi_harness.h) must define:
**   h_subdev ops (struct v4l2_subdev_*_ops instances)
**   int h_fwnode_parse (struct v4l2_fwnode_endpoint *ep);
**   void h_buffer_done (struct vb2_buffer *vb, int state); */
#ifndef H26_ISI_PRELUDE_H
#define H26_ISI_PRELUDE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <linux/videodev2.h>
#include <linux/v4l2-subdev.h>
#include <linux/v4l2-mediabus.h>
#include <linux/media-bus-format.h>
#include "hegel_c.h"

#define CONFIG_PM 1
#define KBUILD_MODNAME "atmel_isi"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;
typedef int32_t s32;
typedef u64 dma_addr_t;
typedef unsigned int gfp_t;
#define GFP_KERNEL 0u
#define __iomem

#define BIT(n) (1UL << (n))
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) ((type *) ((char *) (ptr) - offsetof (type, member)))
#define clamp(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define ENOIOCTLCMD 515
#define ERESTARTSYS 512
#define IS_ERR(p)  ((unsigned long) (p) >= (unsigned long) -4095)
#define PTR_ERR(p) ((long) (p))
#define ERR_PTR(e) ((void *) (long) (e))

/* the hegel test case owning this run's allocations */
extern hegel_testcase *h_tc;
static inline void *h_zalloc (size_t n) { return hegel_alloc (h_tc, n ? n : 1); }

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l->prev = l; }
static inline void __list_add (struct list_head *n, struct list_head *p, struct list_head *nx)
{ nx->prev = n; n->next = nx; n->prev = p; p->next = n; }
static inline void list_add (struct list_head *n, struct list_head *h) { __list_add (n, h, h->next); }
static inline void list_add_tail (struct list_head *n, struct list_head *h) { __list_add (n, h->prev, h); }
static inline void list_del_init (struct list_head *e)
{ e->prev->next = e->next; e->next->prev = e->prev; INIT_LIST_HEAD (e); }
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_entry ((head)->next, typeof (*pos), member), \
       n = list_entry (pos->member.next, typeof (*pos), member); \
       &pos->member != (head); \
       pos = n, n = list_entry (n->member.next, typeof (*n), member))

/* ---- locking, completion, time ---- */
typedef struct { int dummy; } spinlock_t;
struct mutex { int locked; };
#define spin_lock_init(l)              ((void) (l))
#define spin_lock(l)                   ((void) (l))
#define spin_unlock(l)                 ((void) (l))
#define spin_lock_irq(l)               ((void) (l))
#define spin_unlock_irq(l)             ((void) (l))
#define spin_lock_irqsave(l, f)        ((void) (l), (void) (f))
#define spin_unlock_irqrestore(l, f)   ((void) (l), (void) (f))
#define mutex_init(m)                  ((m)->locked = 0)
#define mutex_lock(m)                  ((m)->locked = 1)
#define mutex_unlock(m)                ((m)->locked = 0)
#define mutex_lock_interruptible(m)    ((m)->locked = 1, 0)
struct completion { int done; };
#define init_completion(c)   ((c)->done = 0)
#define complete(c)          ((c)->done++)
/* No interrupts in userspace: the reset/disable handshake always succeeds. */
#define wait_for_completion_timeout(c, t) (1UL)
#define msecs_to_jiffies(m)  ((unsigned long) (m))
extern unsigned long jiffies;
#define HZ 100
#define time_before(a, b) ((long) ((a) - (b)) < 0)
#define time_after(a, b)  ((long) ((b) - (a)) < 0)
#define msleep(ms)        (jiffies += 1)
extern u64 h_ktime;
#define ktime_get_ns()    (++h_ktime)

/* ---- printing, strings ---- */
#define dev_err(dev, ...) ((void) (dev))
#define dev_dbg(dev, ...) ((void) (dev))
static inline size_t strscpy (char *d, const char *s, size_t n)
{
  size_t l = strlen (s);
  if (l >= n) l = n - 1;
  memcpy (d, s, l);
  d[l] = 0;
  return l;
}

/* ---- device model ---- */
struct device_node { int dummy; };
struct fwnode_handle { int dummy; };
struct device { struct device_node *of_node; void *drvdata; };
struct platform_device { struct device dev; };
struct clk { int enabled; };
struct of_device_id { char compatible[128]; };
struct dev_pm_ops {
  int (*runtime_suspend) (struct device *);
  int (*runtime_resume) (struct device *);
  int (*runtime_idle) (struct device *);
};
#define SET_RUNTIME_PM_OPS(s, r, i) .runtime_suspend = s, .runtime_resume = r, .runtime_idle = i,
struct device_driver {
  const char *name;
  const struct of_device_id *of_match_table;
  const struct dev_pm_ops *pm;
};
struct platform_driver {
  struct device_driver driver;
  int (*probe) (struct platform_device *);
  void (*remove) (struct platform_device *);
};
#define of_match_ptr(x) (x)
#define MODULE_DEVICE_TABLE(t, n)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define THIS_MODULE NULL
#define module_platform_driver(d) \
  struct platform_driver *h_registered_driver = &d

static inline void *dev_get_drvdata (struct device *d) { return d->drvdata; }
static inline void platform_set_drvdata (struct platform_device *p, void *v) { p->dev.drvdata = v; }
static inline void *platform_get_drvdata (struct platform_device *p) { return p->dev.drvdata; }
static inline int platform_get_irq (struct platform_device *p, int n) { return 42; }
extern u32 h_regs[0x80 / 4];
static inline void *devm_platform_ioremap_resource (struct platform_device *p, int n)
{ return h_regs; }
#define devm_kzalloc_obj(dev, T, ...) ((typeof (T) *) h_zalloc (sizeof (T)))
static inline void *devm_kmemdup_array (struct device *d, const void *src, size_t n, size_t sz,
                                        gfp_t g)
{ void *p = h_zalloc (n * sz); memcpy (p, src, n * sz); return p; }
static inline struct clk *devm_clk_get (struct device *d, const char *id)
{ return h_zalloc (sizeof (struct clk)); }
static inline int clk_prepare_enable (struct clk *c) { c->enabled = 1; return 0; }
static inline void clk_disable_unprepare (struct clk *c) { c->enabled = 0; }
#define H_DMA_BASE 0x20000000ULL
static inline void *dma_alloc_coherent (struct device *d, size_t sz, dma_addr_t *phys, gfp_t g)
{ *phys = H_DMA_BASE; return h_zalloc (sz); }
static inline void dma_free_coherent (struct device *d, size_t sz, void *p, dma_addr_t phys) { }
typedef int irqreturn_t;
#define IRQ_NONE    0
#define IRQ_HANDLED 1
static inline int devm_request_irq (struct device *d, unsigned int irq,
                                    irqreturn_t (*h) (int, void *), unsigned long f,
                                    const char *n, void *id)
{ return 0; }
/* Runtime PM usage count, and a check that MMIO only happens while the
** device is resumed (enabled by tests with h_pm_strict = 1). */
extern int h_pm_usage, h_pm_strict, h_mmio_suspended;
#define pm_runtime_resume_and_get(d)       (h_pm_usage++, 0)
#define pm_runtime_put(d)                  ((void) h_pm_usage--)
#define pm_runtime_enable(d)               ((void) 0)
#define pm_runtime_disable(d)              ((void) 0)
#define pm_suspend_ignore_children(d, b)   ((void) 0)
static inline void writel (u32 v, volatile void *a)
{
  if (h_pm_strict && h_pm_usage <= 0) h_mmio_suspended++;
  *(volatile u32 *) a = v;
}
static inline u32 readl (const volatile void *a)
{
  if (h_pm_strict && h_pm_usage <= 0) h_mmio_suspended++;
  return *(const volatile u32 *) a;
}

/* ---- OF graph / fwnode ---- */
static inline struct device_node *of_graph_get_endpoint_by_regs (const struct device_node *n,
                                                                 int port, int reg)
{ static struct device_node ep; return &ep; }
#define of_node_put(n) ((void) (n))
#define of_fwnode_handle(n) ((struct fwnode_handle *) (n))
#define V4L2_MBUS_HSYNC_ACTIVE_LOW     BIT (3)
#define V4L2_MBUS_VSYNC_ACTIVE_LOW     BIT (5)
#define V4L2_MBUS_PCLK_SAMPLE_FALLING  BIT (7)
enum v4l2_mbus_type { V4L2_MBUS_UNKNOWN, V4L2_MBUS_PARALLEL, V4L2_MBUS_BT656 };
struct v4l2_mbus_config_parallel { unsigned int flags; unsigned char bus_width; };
struct v4l2_fwnode_endpoint {
  enum v4l2_mbus_type bus_type;
  struct { struct v4l2_mbus_config_parallel parallel; } bus;
};
int h_fwnode_parse (struct v4l2_fwnode_endpoint *ep);
#define v4l2_fwnode_endpoint_parse(fw, ep) h_fwnode_parse (ep)

/* ---- V4L2 core ---- */
struct file { void *priv; };
struct v4l2_ctrl_handler { int dummy; };
struct v4l2_device { int registered; };
struct v4l2_fh;
#define v4l2_device_register(dev, v) ((v)->registered = 1, 0)
#define v4l2_device_unregister(v) ((v)->registered = 0)
struct vb2_queue;
struct v4l2_file_operations {
  void *owner;
  void *unlocked_ioctl;
  int (*open) (struct file *);
  int (*release) (struct file *);
  void *poll, *mmap, *read;
};
struct v4l2_ioctl_ops {
  int (*vidioc_querycap) (struct file *, void *, struct v4l2_capability *);
  int (*vidioc_try_fmt_vid_cap) (struct file *, void *, struct v4l2_format *);
  int (*vidioc_g_fmt_vid_cap) (struct file *, void *, struct v4l2_format *);
  int (*vidioc_s_fmt_vid_cap) (struct file *, void *, struct v4l2_format *);
  int (*vidioc_enum_fmt_vid_cap) (struct file *, void *, struct v4l2_fmtdesc *);
  int (*vidioc_enum_input) (struct file *, void *, struct v4l2_input *);
  int (*vidioc_g_input) (struct file *, void *, unsigned int *);
  int (*vidioc_s_input) (struct file *, void *, unsigned int);
  int (*vidioc_g_parm) (struct file *, void *, struct v4l2_streamparm *);
  int (*vidioc_s_parm) (struct file *, void *, struct v4l2_streamparm *);
  int (*vidioc_enum_framesizes) (struct file *, void *, struct v4l2_frmsizeenum *);
  int (*vidioc_enum_frameintervals) (struct file *, void *, struct v4l2_frmivalenum *);
  void *vidioc_reqbufs, *vidioc_create_bufs, *vidioc_querybuf, *vidioc_qbuf, *vidioc_dqbuf;
  void *vidioc_expbuf, *vidioc_prepare_buf, *vidioc_streamon, *vidioc_streamoff;
  void *vidioc_log_status, *vidioc_subscribe_event, *vidioc_unsubscribe_event;
};
/* never called by the tests: plug the generic helpers as NULL */
#define vb2_ioctl_reqbufs NULL
#define vb2_ioctl_create_bufs NULL
#define vb2_ioctl_querybuf NULL
#define vb2_ioctl_qbuf NULL
#define vb2_ioctl_dqbuf NULL
#define vb2_ioctl_expbuf NULL
#define vb2_ioctl_prepare_buf NULL
#define vb2_ioctl_streamon NULL
#define vb2_ioctl_streamoff NULL
#define v4l2_ctrl_log_status NULL
#define v4l2_ctrl_subscribe_event NULL
#define v4l2_event_unsubscribe NULL
#define video_ioctl2 NULL
#define vb2_fop_poll NULL
#define vb2_fop_mmap NULL
#define vb2_fop_read NULL

struct video_device {
  const struct v4l2_file_operations *fops;
  struct v4l2_device *v4l2_dev;
  struct vb2_queue *queue;
  char name[64];
  void (*release) (struct video_device *);
  const struct v4l2_ioctl_ops *ioctl_ops;
  struct mutex *lock;
  u32 device_caps;
  struct v4l2_ctrl_handler *ctrl_handler;
  void *drvdata;
  int registered;
};
static inline struct video_device *video_device_alloc (void)
{ return h_zalloc (sizeof (struct video_device)); }
static inline void video_device_release (struct video_device *v) { }
static inline void video_set_drvdata (struct video_device *v, void *d) { v->drvdata = d; }
#define video_drvdata(f) ((f)->priv)
#define video_devdata(f) ((struct video_device *) NULL)
#define VFL_TYPE_VIDEO 0
static inline int video_register_device (struct video_device *v, int t, int nr)
{ v->registered = 1; return 0; }
static inline void video_unregister_device (struct video_device *v) { v->registered = 0; }
static inline int video_is_registered (struct video_device *v) { return v->registered; }
#define video_device_node_name(v) "video0"
#define v4l2_g_parm_cap(vdev, sd, a) 0
#define v4l2_s_parm_cap(vdev, sd, a) 0
#define v4l2_fh_open(f) 0
#define v4l2_fh_is_singular_file(f) 1
#define v4l2_fh_release(f) 0

/* ---- subdev ---- */
struct v4l2_subdev;
struct v4l2_subdev_client_info;
struct v4l2_subdev_pad_config {
  struct v4l2_mbus_framefmt format;
  struct v4l2_rect crop;
  struct v4l2_rect compose;
};
struct v4l2_subdev_state {
  struct v4l2_subdev *sd;
  struct v4l2_subdev_pad_config *pads;
};
#define v4l2_subdev_state_get_crop(state, pad, ...) (&(state)->pads[(pad)].crop)
struct v4l2_subdev_core_ops { int (*s_power) (struct v4l2_subdev *sd, int on); };
struct v4l2_subdev_video_ops { int (*s_stream) (struct v4l2_subdev *sd, int enable); };
struct v4l2_subdev_pad_ops {
  int (*enum_mbus_code) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state,
                         struct v4l2_subdev_mbus_code_enum *code);
  int (*enum_frame_size) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state,
                          struct v4l2_subdev_frame_size_enum *fse);
  int (*enum_frame_interval) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state,
                              struct v4l2_subdev_frame_interval_enum *fie);
  int (*set_fmt) (struct v4l2_subdev *sd, const struct v4l2_subdev_client_info *ci,
                  struct v4l2_subdev_state *state, struct v4l2_subdev_format *format);
};
struct v4l2_subdev_ops {
  const struct v4l2_subdev_core_ops *core;
  const struct v4l2_subdev_video_ops *video;
  const struct v4l2_subdev_pad_ops *pad;
};
struct v4l2_subdev {
  const struct v4l2_subdev_ops *ops;
  char name[32];
  struct v4l2_ctrl_handler *ctrl_handler;
};
/* Same dispatch as include/media/v4l2-subdev.h, minus the call wrappers. */
#define v4l2_subdev_call(sd, o, f, args...) \
  ({ \
    struct v4l2_subdev *__sd = (sd); \
    int __result; \
    if (!__sd) __result = -ENODEV; \
    else if (!__sd->ops->o) __result = -ENOIOCTLCMD; \
    else if (__sd->ops->o->f) __result = __sd->ops->o->f (__sd, ##args); \
    else __result = -ENOIOCTLCMD; \
    __result; \
  })
static inline void v4l2_fill_pix_format (struct v4l2_pix_format *p,
                                         const struct v4l2_mbus_framefmt *m)
{
  p->width = m->width; p->height = m->height; p->field = m->field;
  p->colorspace = m->colorspace; p->ycbcr_enc = m->ycbcr_enc;
  p->quantization = m->quantization; p->xfer_func = m->xfer_func;
}
static inline void v4l2_fill_mbus_format (struct v4l2_mbus_framefmt *m,
                                          const struct v4l2_pix_format *p, u32 code)
{
  m->width = p->width; m->height = p->height; m->field = p->field;
  m->colorspace = p->colorspace; m->ycbcr_enc = p->ycbcr_enc;
  m->quantization = p->quantization; m->xfer_func = p->xfer_func; m->code = code;
}

/* ---- async notifier ---- */
struct v4l2_async_connection { int dummy; };
struct v4l2_async_notifier;
struct v4l2_async_notifier_operations {
  int (*bound) (struct v4l2_async_notifier *, struct v4l2_subdev *,
                struct v4l2_async_connection *);
  int (*complete) (struct v4l2_async_notifier *);
  void (*unbind) (struct v4l2_async_notifier *, struct v4l2_subdev *,
                  struct v4l2_async_connection *);
};
struct v4l2_async_notifier { const struct v4l2_async_notifier_operations *ops; };
#define v4l2_async_nf_init(nf, v) ((void) (nf))
#define v4l2_async_nf_add_fwnode_remote(nf, fw, type) \
  ((type *) h_zalloc (sizeof (type)))
#define v4l2_async_nf_register(nf) 0
#define v4l2_async_nf_unregister(nf) ((void) (nf))
#define v4l2_async_nf_cleanup(nf) ((void) (nf))

/* ---- videobuf2 ---- */
enum vb2_buffer_state {
  VB2_BUF_STATE_DEQUEUED, VB2_BUF_STATE_IN_REQUEST, VB2_BUF_STATE_PREPARING,
  VB2_BUF_STATE_QUEUED, VB2_BUF_STATE_ACTIVE, VB2_BUF_STATE_DONE, VB2_BUF_STATE_ERROR,
};
#define VB2_MMAP   BIT (0)
#define VB2_USERPTR BIT (1)
#define VB2_READ   BIT (2)
#define VB2_WRITE  BIT (3)
#define VB2_DMABUF BIT (4)
struct vb2_buffer {
  struct vb2_queue *vb2_queue;
  u64 timestamp;
  unsigned long plane_size;
  unsigned long payload;
  dma_addr_t dma;
};
struct vb2_v4l2_buffer { struct vb2_buffer vb2_buf; u32 sequence; u32 field; };
#define to_vb2_v4l2_buffer(vb) container_of (vb, struct vb2_v4l2_buffer, vb2_buf)
struct vb2_ops {
  int (*queue_setup) (struct vb2_queue *q, unsigned int *num_buffers, unsigned int *num_planes,
                      unsigned int sizes[], struct device *alloc_devs[]);
  int (*buf_init) (struct vb2_buffer *vb);
  int (*buf_prepare) (struct vb2_buffer *vb);
  void (*buf_cleanup) (struct vb2_buffer *vb);
  void (*buf_queue) (struct vb2_buffer *vb);
  int (*start_streaming) (struct vb2_queue *q, unsigned int count);
  void (*stop_streaming) (struct vb2_queue *q);
};
struct vb2_mem_ops { int dummy; };
extern const struct vb2_mem_ops vb2_dma_contig_memops;
struct vb2_queue {
  unsigned int type, io_modes;
  struct mutex *lock;
  void *drv_priv;
  unsigned int buf_struct_size;
  const struct vb2_ops *ops;
  const struct vb2_mem_ops *mem_ops;
  u32 timestamp_flags;
  unsigned int min_queued_buffers;
  struct device *dev;
  int streaming;
};
static inline void *vb2_get_drv_priv (struct vb2_queue *q) { return q->drv_priv; }
static inline int vb2_is_streaming (struct vb2_queue *q) { return q->streaming; }
static inline unsigned long vb2_plane_size (struct vb2_buffer *vb, unsigned int p)
{ return vb->plane_size; }
static inline void vb2_set_plane_payload (struct vb2_buffer *vb, unsigned int p,
                                          unsigned long size)
{ vb->payload = size; }
static inline dma_addr_t vb2_dma_contig_plane_dma_addr (struct vb2_buffer *vb, unsigned int p)
{ return vb->dma; }
void h_buffer_done (struct vb2_buffer *vb, int state);
#define vb2_buffer_done(vb, st) h_buffer_done ((vb), (st))
static inline int vb2_queue_init (struct vb2_queue *q) { return 0; }
#define _vb2_fop_release(f, l) 0

/* media/v4l2-image-sizes.h */
#define VGA_WIDTH  640
#define VGA_HEIGHT 480

#endif
