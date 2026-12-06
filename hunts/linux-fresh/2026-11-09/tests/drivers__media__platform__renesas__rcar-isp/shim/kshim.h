/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* One userspace stand-in for every kernel header the R-Car ISP driver
** (drivers/media/platform/renesas/rcar-isp/) includes.  Each file under
** shim/linux/ and shim/media/ just includes this one.  Written from the
** call sites in core.c / core-io.c / csisp.c, not copied from the kernel:
** types carry only the fields the driver touches, hardware and framework
** calls are hooks the tests drive and observe (see the shim_* globals). */
#ifndef RISP_KSHIM_H
#define RISP_KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

#include "hegel_c.h"

/* ---- basic types and macros ---- */
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
typedef u32 __u32;
typedef u8 __u8;
typedef u64 dma_addr_t;

#define __iomem
#define fallthrough __attribute__((__fallthrough__))
#define KBUILD_MODNAME "rcar-isp"
#define THIS_MODULE ((void *)0)

#define BIT(n) (1UL << (n))
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (63 - (h))))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define ALIGN(x, a) (((x) + ((__typeof__(x))(a) - 1)) & ~((__typeof__(x))(a) - 1))
#define round_up(x, y) ((((x) - 1) | ((__typeof__(x))((y) - 1))) + 1)
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))
/* kernel semantics: min(max(v, lo), hi) */
#define clamp(v, lo, hi) ({ \
  __typeof__(v) __cv = (v); __typeof__(v) __clo = (lo); __typeof__(v) __chi = (hi); \
  __typeof__(v) __cm = __cv > __clo ? __cv : __clo; __cm < __chi ? __cm : __chi; })

static inline unsigned long __ffs (unsigned long w) { return (unsigned long) __builtin_ctzl (w); }
static inline unsigned long __fls (unsigned long w) { return 63UL - (unsigned long) __builtin_clzl (w); }

#define EXPORT_SYMBOL(x) extern int shim_module_dummy
#define EXPORT_SYMBOL_GPL(x) extern int shim_module_dummy
#define MODULE_AUTHOR(x) extern int shim_module_dummy
#define MODULE_DESCRIPTION(x) extern int shim_module_dummy
#define MODULE_LICENSE(x) extern int shim_module_dummy
#define MODULE_DEVICE_TABLE(t, x) extern int shim_module_dummy
#define module_platform_driver(x) extern int shim_module_dummy

#define ENOIOCTLCMD 515
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *) e; }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline bool IS_ERR (const void *p)
{ return (unsigned long) p >= (unsigned long) -MAX_ERRNO; }
static inline bool IS_ERR_OR_NULL (const void *p) { return !p || IS_ERR (p); }
static inline int PTR_ERR_OR_ZERO (const void *p) { return IS_ERR (p) ? (int) PTR_ERR (p) : 0; }

/* A WARN_ON reached by valid input is a finding: fail the case. */
static int shim_warn_count;
#define WARN_ON(c) ({ int __w = !!(c); \
  if (__w) { shim_warn_count++; \
    hegel_fail ("WARN_ON hit at " __FILE__ ":" HEGEL__STR(__LINE__)); } \
  __w; })

#define dev_err(d, ...) do { (void)(d); } while (0)
#define dev_info(d, ...) do { (void)(d); } while (0)
#define dev_dbg(d, ...) do { (void)(d); } while (0)
#define v4l2_info(d, ...) do { (void)(d); } while (0)

#define strscpy(d, s, n) snprintf ((char *)(d), (n), "%s", (s))

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void shim_list_add (struct list_head *n, struct list_head *p, struct list_head *nx)
{ nx->prev = n; n->next = nx; n->prev = p; p->next = n; }
static inline void list_add_tail (struct list_head *n, struct list_head *h)
{ shim_list_add (n, h->prev, h); }
static inline void list_del (struct list_head *e)
{
  e->next->prev = e->prev;
  e->prev->next = e->next;
  e->next = (struct list_head *) 0x100;   /* poison, as the kernel does */
  e->prev = (struct list_head *) 0x122;
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(p, type, member) container_of (p, type, member)
#define list_first_entry_or_null(head, type, member) ({ \
  struct list_head *__lh = (head); struct list_head *__lp = __lh->next; \
  __lp != __lh ? list_entry (__lp, type, member) : NULL; })
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_entry ((head)->next, __typeof__(*pos), member), \
       n = list_entry (pos->member.next, __typeof__(*pos), member); \
       &pos->member != (head); \
       pos = n, n = list_entry (n->member.next, __typeof__(*n), member))

/* ---- locks (single-threaded harness) ---- */
struct mutex { int dummy; };
typedef struct { int dummy; } spinlock_t;
#define mutex_init(m) ((void)(m))
#define mutex_destroy(m) ((void)(m))
#define mutex_lock(m) ((void)(m))
#define mutex_unlock(m) ((void)(m))
#define mutex_lock_interruptible(m) ((void)(m), 0)
#define spin_lock_init(l) ((void)(l))
#define lockdep_assert_held(l) ((void)(l))
#define guard(t) (void)
#define scoped_guard(t, ...) if (((void)(__VA_ARGS__)), 1)

/* ---- memory (counted so tests can see leaks) ---- */
static long shim_kalloc_live;
static inline void *shim_kzalloc (size_t n)
{
  void *p = calloc (1, n);
  if (p)
    shim_kalloc_live++;
  return p;
}
#define kzalloc_obj(P, ...) ((__typeof__(P) *) shim_kzalloc (sizeof (P)))
#define devm_kzalloc_obj(dev, P, ...) ((__typeof__(P) *) calloc (1, sizeof (P)))
static inline void kfree (const void *p)
{
  if (p) {
    shim_kalloc_live--;
    free ((void *) p);
  }
}

/* ---- MMIO: the tests point base/csbase at plain zeroed arrays ---- */
static inline void iowrite32 (u32 v, void __iomem *a) { *(volatile u32 *) a = v; }
static inline u32 ioread32 (const void __iomem *a) { return *(const volatile u32 *) a; }

/* ---- time ---- */
static void (*shim_sleep_hook) (void);
static unsigned long shim_sleep_calls;
static inline void usleep_range (unsigned long a, unsigned long b)
{
  (void) a; (void) b;
  shim_sleep_calls++;
  if (shim_sleep_hook)
    shim_sleep_hook ();
}
static u64 shim_ns;
static inline u64 ktime_get_ns (void) { return ++shim_ns; }

/* ---- devices, platform, OF, fwnode ---- */
struct device_node;
struct fwnode_handle;
struct device {
  const char *init_name;
  struct device_node *of_node;
  struct fwnode_handle *fwnode;
  void *drvdata;
};
static inline const char *dev_name (const struct device *d)
{ return d && d->init_name ? d->init_name : "shimdev"; }
static inline void put_device (struct device *d) { (void) d; }
struct platform_device { struct device dev; };
struct resource { u64 start, end; };
#define IORESOURCE_MEM 0x00000200
struct of_device_id { char compatible[128]; };
struct platform_driver {
  struct {
    const char *name;
    bool suppress_bind_attrs;
    const struct of_device_id *of_match_table;
  } driver;
  int (*probe) (struct platform_device *);
  void (*remove) (struct platform_device *);
};
static inline struct resource *platform_get_resource_byname (struct platform_device *p,
                                                             unsigned int t, const char *n)
{ (void) p; (void) t; (void) n; return NULL; }
static inline void __iomem *devm_ioremap_resource (struct device *d, const struct resource *r)
{ (void) d; (void) r; return ERR_PTR (-ENODEV); }
static inline void __iomem *devm_platform_ioremap_resource (struct platform_device *p,
                                                            unsigned int i)
{ (void) p; (void) i; return ERR_PTR (-ENODEV); }
static inline int platform_get_irq_byname (struct platform_device *p, const char *n)
{ (void) p; (void) n; return -ENXIO; }
static inline void platform_set_drvdata (struct platform_device *p, void *d) { p->dev.drvdata = d; }
static inline void *platform_get_drvdata (const struct platform_device *p) { return p->dev.drvdata; }
typedef int irqreturn_t;
#define IRQ_NONE 0
#define IRQ_HANDLED 1
#define IRQF_SHARED 0x80
typedef irqreturn_t (*irq_handler_t) (int, void *);
static inline int devm_request_irq (struct device *d, unsigned int irq, irq_handler_t h,
                                    unsigned long f, const char *n, void *data)
{ (void) d; (void) irq; (void) h; (void) f; (void) n; (void) data; return 0; }
static inline struct device_node *of_parse_phandle (const struct device_node *np,
                                                    const char *n, int i)
{ (void) np; (void) n; (void) i; return NULL; }
static inline struct platform_device *of_find_device_by_node (struct device_node *np)
{ (void) np; return NULL; }
static inline void of_node_put (struct device_node *np) { (void) np; }
#define to_of_node(f) ((struct device_node *) NULL)
static inline struct fwnode_handle *dev_fwnode (struct device *d) { return d->fwnode; }
static inline struct fwnode_handle *fwnode_graph_get_endpoint_by_id (
    const struct fwnode_handle *f, u32 port, u32 ep, unsigned long flags)
{ (void) f; (void) port; (void) ep; (void) flags; return NULL; }
static inline struct fwnode_handle *fwnode_graph_get_remote_endpoint (
    const struct fwnode_handle *f)
{ (void) f; return NULL; }
static inline void fwnode_handle_put (struct fwnode_handle *f) { (void) f; }

/* ---- clocks, resets, runtime PM: counted, with injectable failures ---- */
struct clk;
struct reset_control;
static int shim_pm_refs;          /* pm_runtime_resume_and_get minus pm_runtime_put */
static int shim_pm_get_ret;       /* next resume_and_get result (0 = success) */
static int shim_rst_deasserted;   /* deassert minus assert */
static int shim_rst_deassert_ret;
static int shim_rst_resets;
static int shim_clk_enabled;
static int shim_clk_ret;
static inline void pm_runtime_enable (struct device *d) { (void) d; }
static inline void pm_runtime_disable (struct device *d) { (void) d; }
static inline int pm_runtime_resume_and_get (struct device *d)
{
  (void) d;
  if (shim_pm_get_ret)
    return shim_pm_get_ret;
  shim_pm_refs++;
  return 0;
}
static inline int pm_runtime_put (struct device *d) { (void) d; shim_pm_refs--; return 0; }
static inline int reset_control_deassert (struct reset_control *r)
{
  (void) r;
  if (shim_rst_deassert_ret)
    return shim_rst_deassert_ret;
  shim_rst_deasserted++;
  return 0;
}
static inline int reset_control_assert (struct reset_control *r)
{ (void) r; shim_rst_deasserted--; return 0; }
static inline int reset_control_reset (struct reset_control *r)
{ (void) r; shim_rst_resets++; return 0; }
static inline struct reset_control *devm_reset_control_get (struct device *d, const char *id)
{ (void) d; (void) id; return NULL; }
static inline struct reset_control *devm_reset_control_get_shared (struct device *d,
                                                                   const char *id)
{ (void) d; (void) id; return NULL; }
static inline struct clk *devm_clk_get (struct device *d, const char *id)
{ (void) d; (void) id; return NULL; }
static inline int clk_prepare_enable (struct clk *c)
{
  (void) c;
  if (shim_clk_ret)
    return shim_clk_ret;
  shim_clk_enabled++;
  return 0;
}
static inline void clk_disable_unprepare (struct clk *c) { (void) c; shim_clk_enabled--; }

/* ---- uapi: videodev2 subset (values as upstream, fields the driver uses) ---- */
#define v4l2_fourcc(a, b, c, d) \
  ((u32)(a) | ((u32)(b) << 8) | ((u32)(c) << 16) | ((u32)(d) << 24))
#define V4L2_PIX_FMT_SBGGR8  v4l2_fourcc('B', 'A', '8', '1')
#define V4L2_PIX_FMT_SGBRG8  v4l2_fourcc('G', 'B', 'R', 'G')
#define V4L2_PIX_FMT_SGRBG8  v4l2_fourcc('G', 'R', 'B', 'G')
#define V4L2_PIX_FMT_SRGGB8  v4l2_fourcc('R', 'G', 'G', 'B')
#define V4L2_PIX_FMT_SBGGR10 v4l2_fourcc('B', 'G', '1', '0')
#define V4L2_PIX_FMT_SGBRG10 v4l2_fourcc('G', 'B', '1', '0')
#define V4L2_PIX_FMT_SGRBG10 v4l2_fourcc('B', 'A', '1', '0')
#define V4L2_PIX_FMT_SRGGB10 v4l2_fourcc('R', 'G', '1', '0')
#define V4L2_PIX_FMT_SBGGR12 v4l2_fourcc('B', 'G', '1', '2')
#define V4L2_PIX_FMT_SGBRG12 v4l2_fourcc('G', 'B', '1', '2')
#define V4L2_PIX_FMT_SGRBG12 v4l2_fourcc('B', 'A', '1', '2')
#define V4L2_PIX_FMT_SRGGB12 v4l2_fourcc('R', 'G', '1', '2')
#define V4L2_PIX_FMT_GREY    v4l2_fourcc('G', 'R', 'E', 'Y')
#define V4L2_PIX_FMT_Y10     v4l2_fourcc('Y', '1', '0', ' ')
#define V4L2_PIX_FMT_Y12     v4l2_fourcc('Y', '1', '2', ' ')
#define V4L2_PIX_FMT_XBGR32  v4l2_fourcc('X', 'R', '2', '4')
#define V4L2_PIX_FMT_NV16M   v4l2_fourcc('N', 'M', '1', '6')
#define V4L2_META_FMT_RPPX1_PARAMS v4l2_fourcc('R', 'P', 'X', 'P')
#define V4L2_META_FMT_RPPX1_STATS  v4l2_fourcc('R', 'P', 'X', 'S')

enum { V4L2_FIELD_ANY = 0, V4L2_FIELD_NONE = 1 };
enum { V4L2_COLORSPACE_DEFAULT = 0, V4L2_COLORSPACE_SRGB = 8, V4L2_COLORSPACE_RAW = 11 };
enum { V4L2_XFER_FUNC_DEFAULT = 0, V4L2_XFER_FUNC_SRGB = 2, V4L2_XFER_FUNC_NONE = 5 };
enum { V4L2_YCBCR_ENC_DEFAULT = 0, V4L2_YCBCR_ENC_601 = 1 };
enum { V4L2_QUANTIZATION_DEFAULT = 0, V4L2_QUANTIZATION_FULL_RANGE = 1,
       V4L2_QUANTIZATION_LIM_RANGE = 2 };
enum v4l2_buf_type {
  V4L2_BUF_TYPE_VIDEO_CAPTURE = 1,
  V4L2_BUF_TYPE_VIDEO_OUTPUT = 2,
  V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE = 9,
  V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE = 10,
  V4L2_BUF_TYPE_META_CAPTURE = 13,
  V4L2_BUF_TYPE_META_OUTPUT = 14,
};
#define V4L2_TYPE_IS_MULTIPLANAR(t) \
  ((t) == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE || (t) == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE)
#define V4L2_CAP_VIDEO_CAPTURE_MPLANE 0x00001000
#define V4L2_CAP_VIDEO_OUTPUT_MPLANE  0x00002000
#define V4L2_CAP_META_CAPTURE         0x00800000
#define V4L2_CAP_META_OUTPUT          0x08000000
#define V4L2_CAP_STREAMING            0x04000000
#define V4L2_CAP_IO_MC                0x20000000
#define V4L2_FRMSIZE_TYPE_DISCRETE 1
#define V4L2_FRMSIZE_TYPE_STEPWISE 3
#define V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC 0x00002000
#define VIDEO_MAX_PLANES 8

struct v4l2_plane_pix_format { u32 sizeimage; u32 bytesperline; };
struct v4l2_pix_format_mplane {
  u32 width, height, pixelformat, field, colorspace;
  struct v4l2_plane_pix_format plane_fmt[VIDEO_MAX_PLANES];
  u8 num_planes, flags, ycbcr_enc, quantization, xfer_func;
};
struct v4l2_meta_format { u32 dataformat; u32 buffersize; u32 width, height, bytesperline; };
struct v4l2_format {
  u32 type;
  union {
    struct v4l2_pix_format_mplane pix_mp;
    struct v4l2_meta_format meta;
    u8 raw_data[200];
  } fmt;
};
struct v4l2_fmtdesc { u32 index; u32 type; u32 flags; u8 description[32]; u32 pixelformat; };
struct v4l2_frmsize_stepwise {
  u32 min_width, max_width, step_width, min_height, max_height, step_height;
};
struct v4l2_frmsizeenum {
  u32 index, pixel_format, type;
  struct v4l2_frmsize_stepwise stepwise;
};
struct v4l2_capability { u8 driver[16]; u8 card[32]; u8 bus_info[32]; u32 version; };

/* ---- uapi: media bus codes and CSI-2 data types (upstream values) ---- */
#define MEDIA_BUS_FMT_RGB888_1X24   0x100a
#define MEDIA_BUS_FMT_SBGGR10_1X10  0x3007
#define MEDIA_BUS_FMT_SBGGR12_1X12  0x3008
#define MEDIA_BUS_FMT_SBGGR8_1X8    0x3001
#define MEDIA_BUS_FMT_SGBRG10_1X10  0x300e
#define MEDIA_BUS_FMT_SGBRG12_1X12  0x3010
#define MEDIA_BUS_FMT_SGBRG8_1X8    0x3013
#define MEDIA_BUS_FMT_SGRBG10_1X10  0x300a
#define MEDIA_BUS_FMT_SGRBG12_1X12  0x3011
#define MEDIA_BUS_FMT_SGRBG8_1X8    0x3002
#define MEDIA_BUS_FMT_SRGGB10_1X10  0x300f
#define MEDIA_BUS_FMT_SRGGB12_1X12  0x3012
#define MEDIA_BUS_FMT_SRGGB8_1X8    0x3014
#define MEDIA_BUS_FMT_UYVY8_1X16    0x200f
#define MEDIA_BUS_FMT_UYVY8_2X8     0x2006
#define MEDIA_BUS_FMT_Y10_1X10      0x200a
#define MEDIA_BUS_FMT_YUYV10_2X10   0x200b
#define MEDIA_BUS_FMT_YUYV12_1X24   0x2022
#define MEDIA_BUS_FMT_YUYV8_1X16    0x2011
#define MIPI_CSI2_DT_YUV422_8B 0x1e
#define MIPI_CSI2_DT_RGB888    0x24
#define MIPI_CSI2_DT_RAW8      0x2a
#define MIPI_CSI2_DT_RAW10     0x2b
#define MIPI_CSI2_DT_RAW12     0x2c

/* ---- RPP-X1 uapi / v4l2-isp ---- */
struct v4l2_isp_buffer { u32 version; u32 data_size; u8 data[]; };
#define v4l2_isp_buffer_size(max_size) (offsetof (struct v4l2_isp_buffer, data) + (max_size))
#define RPPX1_PARAMS_MAX_SIZE 8192   /* stand-in value; only sets meta buffersize */
#define RPPX1_STATS_MAX_SIZE 4096

/* ---- media controller ---- */
struct media_device;
struct media_pad { unsigned long flags; };
struct media_entity_operations { const void *link_validate; };
struct media_entity { u32 function; const struct media_entity_operations *ops; };
#define MEDIA_PAD_FL_SINK (1U << 0)
#define MEDIA_PAD_FL_SOURCE (1U << 1)
#define MEDIA_LNK_FL_ENABLED (1U << 0)
#define MEDIA_LNK_FL_IMMUTABLE (1U << 1)
#define MEDIA_ENT_F_VID_MUX 0x00004001
static inline int media_entity_pads_init (struct media_entity *e, u16 n, struct media_pad *p)
{ (void) e; (void) n; (void) p; return 0; }
static inline int media_create_pad_link (struct media_entity *s, u16 sp, struct media_entity *k,
                                         u16 kp, u32 flags)
{ (void) s; (void) sp; (void) k; (void) kp; (void) flags; return 0; }
static inline int media_entity_get_fwnode_pad (struct media_entity *e,
                                               const struct fwnode_handle *f,
                                               unsigned long flags)
{ (void) e; (void) f; (void) flags; return 0; }

/* ---- videobuf2 ---- */
#define VB2_MAX_PLANES 8
#define VB2_MMAP (1 << 0)
#define VB2_DMABUF (1 << 4)
enum vb2_buffer_state {
  VB2_BUF_STATE_DEQUEUED, VB2_BUF_STATE_IN_REQUEST, VB2_BUF_STATE_PREPARING,
  VB2_BUF_STATE_QUEUED, VB2_BUF_STATE_ACTIVE, VB2_BUF_STATE_DONE, VB2_BUF_STATE_ERROR,
};
struct vb2_queue;
struct vb2_buffer;
struct vb2_ops {
  int (*queue_setup) (struct vb2_queue *q, unsigned int *num_buffers, unsigned int *num_planes,
                      unsigned int sizes[], struct device *alloc_devs[]);
  int (*buf_init) (struct vb2_buffer *vb);
  void (*buf_cleanup) (struct vb2_buffer *vb);
  int (*buf_prepare) (struct vb2_buffer *vb);
  void (*buf_queue) (struct vb2_buffer *vb);
  int (*start_streaming) (struct vb2_queue *q, unsigned int count);
  void (*stop_streaming) (struct vb2_queue *q);
};
struct vb2_mem_ops { int dummy; };
static const struct vb2_mem_ops vb2_dma_contig_memops;
struct vb2_queue {
  unsigned int type;
  unsigned int io_modes;
  const struct vb2_ops *ops;
  const struct vb2_mem_ops *mem_ops;
  struct mutex *lock;
  void *drv_priv;
  unsigned int buf_struct_size;
  u32 timestamp_flags;
  struct device *dev;
  int busy;                 /* what vb2_is_busy reports */
  int owned_by_drv;         /* buffers buf_queue'd and not yet vb2_buffer_done */
  int wait_calls;
};
struct vb2_buffer {
  struct vb2_queue *vb2_queue;
  unsigned int num_planes;
  struct {
    unsigned long length;
    unsigned long bytesused;
    void *mem;
    dma_addr_t dma;
  } planes[VB2_MAX_PLANES];
  u64 timestamp;
  /* harness bookkeeping */
  int in_driver;            /* between buf_queue and vb2_buffer_done */
  int done_count;
  enum vb2_buffer_state last_state;
};
struct vb2_v4l2_buffer { struct vb2_buffer vb2_buf; u32 sequence; };
#define to_vb2_v4l2_buffer(vb) container_of (vb, struct vb2_v4l2_buffer, vb2_buf)
static inline void *vb2_get_drv_priv (struct vb2_queue *q) { return q->drv_priv; }
static inline bool vb2_is_busy (struct vb2_queue *q) { return q->busy != 0; }
static inline unsigned long vb2_plane_size (struct vb2_buffer *vb, unsigned int plane)
{ return plane < vb->num_planes ? vb->planes[plane].length : 0; }
static inline void vb2_set_plane_payload (struct vb2_buffer *vb, unsigned int plane,
                                          unsigned long size)
{
  if (plane < vb->num_planes)
    vb->planes[plane].bytesused = size;
}
static inline void *vb2_plane_vaddr (struct vb2_buffer *vb, unsigned int plane)
{ return plane < vb->num_planes ? vb->planes[plane].mem : NULL; }
static inline dma_addr_t vb2_dma_contig_plane_dma_addr (struct vb2_buffer *vb, unsigned int plane)
{ return vb->planes[plane].dma; }
/* vb2_buffer_done on a buffer the driver does not own is the vb2 core's
** "buffer completed twice / not queued" condition: fail the case. */
static inline void vb2_buffer_done (struct vb2_buffer *vb, enum vb2_buffer_state state)
{
  vb->done_count++;
  vb->last_state = state;
  if (!vb->in_driver)
    hegel_fail ("vb2_buffer_done on a buffer the driver does not own "
                "(completed twice, or never queued)");
  vb->in_driver = 0;
  vb->vb2_queue->owned_by_drv--;
}
static void (*shim_wait_all_hook) (struct vb2_queue *q);
static inline int vb2_wait_for_all_buffers (struct vb2_queue *q)
{
  q->wait_calls++;
  if (shim_wait_all_hook)
    shim_wait_all_hook (q);
  return 0;
}
static inline int vb2_queue_init (struct vb2_queue *q) { (void) q; return 0; }

/* ---- video device, file, ioctl tables ---- */
struct v4l2_device { struct media_device *mdev; };
struct v4l2_ioctl_ops;
struct v4l2_file_operations;
struct video_device {
  char name[64];
  int vfl_dir;
  u32 device_caps;
  const struct v4l2_ioctl_ops *ioctl_ops;
  struct media_entity entity;
  struct v4l2_device *v4l2_dev;
  struct vb2_queue *queue;
  void (*release) (struct video_device *);
  struct mutex *lock;
  const struct v4l2_file_operations *fops;
  void *drvdata;
  int registered;
};
#define VFL_DIR_RX 1
#define VFL_DIR_TX 2
#define VFL_TYPE_VIDEO 0
struct file { void *private_data; struct video_device *vdev; };
static inline struct video_device *video_devdata (struct file *f) { return f->vdev; }
static inline void *video_drvdata (struct file *f) { return f->vdev->drvdata; }
static inline void video_set_drvdata (struct video_device *v, void *d) { v->drvdata = d; }
static inline int video_register_device (struct video_device *v, int type, int nr)
{ (void) type; (void) nr; v->registered = 1; return 0; }
static inline bool video_is_registered (struct video_device *v) { return v->registered != 0; }
static inline void vb2_video_unregister_device (struct video_device *v) { v->registered = 0; }
static inline const char *video_device_node_name (struct video_device *v)
{ (void) v; return "video0"; }
static inline void video_device_release_empty (struct video_device *v) { (void) v; }
static inline int v4l2_fh_open (struct file *f) { (void) f; return 0; }
static inline int v4l2_fh_release (struct file *f) { (void) f; return 0; }
static inline int _vb2_fop_release (struct file *f, struct mutex *m) { (void) f; (void) m; return 0; }
static inline int v4l2_pipeline_pm_get (struct media_entity *e) { (void) e; return 0; }
static inline void v4l2_pipeline_pm_put (struct media_entity *e) { (void) e; }
#define video_ioctl2 ((const void *) 0)
#define vb2_fop_poll ((const void *) 0)
#define vb2_fop_mmap ((const void *) 0)
#define vb2_fop_read ((const void *) 0)
#define vb2_ioctl_reqbufs ((const void *) 0)
#define vb2_ioctl_querybuf ((const void *) 0)
#define vb2_ioctl_qbuf ((const void *) 0)
#define vb2_ioctl_expbuf ((const void *) 0)
#define vb2_ioctl_dqbuf ((const void *) 0)
#define vb2_ioctl_create_bufs ((const void *) 0)
#define vb2_ioctl_prepare_buf ((const void *) 0)
#define vb2_ioctl_streamon ((const void *) 0)
#define vb2_ioctl_streamoff ((const void *) 0)
struct v4l2_file_operations {
  void *owner;
  const void *unlocked_ioctl;
  int (*open) (struct file *);
  int (*release) (struct file *);
  const void *poll, *mmap, *read;
};
typedef int (*shim_cap_fn) (struct file *, void *, struct v4l2_capability *);
typedef int (*shim_fmtdesc_fn) (struct file *, void *, struct v4l2_fmtdesc *);
typedef int (*shim_fmt_fn) (struct file *, void *, struct v4l2_format *);
typedef int (*shim_frmsize_fn) (struct file *, void *, struct v4l2_frmsizeenum *);
struct v4l2_ioctl_ops {
  shim_cap_fn vidioc_querycap;
  shim_fmtdesc_fn vidioc_enum_fmt_vid_out, vidioc_enum_fmt_vid_cap;
  shim_fmtdesc_fn vidioc_enum_fmt_meta_out, vidioc_enum_fmt_meta_cap;
  shim_fmt_fn vidioc_g_fmt_vid_out_mplane, vidioc_s_fmt_vid_out_mplane,
      vidioc_try_fmt_vid_out_mplane;
  shim_fmt_fn vidioc_g_fmt_vid_cap_mplane, vidioc_s_fmt_vid_cap_mplane,
      vidioc_try_fmt_vid_cap_mplane;
  shim_fmt_fn vidioc_g_fmt_meta_out, vidioc_s_fmt_meta_out, vidioc_try_fmt_meta_out;
  shim_fmt_fn vidioc_g_fmt_meta_cap, vidioc_s_fmt_meta_cap, vidioc_try_fmt_meta_cap;
  shim_frmsize_fn vidioc_enum_framesizes;
  const void *vidioc_reqbufs, *vidioc_querybuf, *vidioc_qbuf, *vidioc_expbuf,
      *vidioc_dqbuf, *vidioc_create_bufs, *vidioc_prepare_buf, *vidioc_streamon,
      *vidioc_streamoff;
};

/* ---- v4l2 subdev ---- */
#define V4L2_SUBDEV_NAME_SIZE 52
#define V4L2_SUBDEV_FL_HAS_DEVNODE (1U << 2)
#define V4L2_SUBDEV_FL_STREAMS (1U << 4)
#define V4L2_SUBDEV_ROUTE_FL_ACTIVE (1U << 0)
#define V4L2_SUBDEV_ROUTING_ONLY_1_TO_1 (1U << 5)
#define V4L2_SUBDEV_ROUTING_NO_SOURCE_MULTIPLEXING (1U << 4)
#define V4L2_FRAME_DESC_ENTRY_MAX 8
enum v4l2_subdev_format_whence { V4L2_SUBDEV_FORMAT_TRY = 0, V4L2_SUBDEV_FORMAT_ACTIVE = 1 };

struct v4l2_mbus_framefmt {
  u32 width, height, code, field, colorspace;
  u16 ycbcr_enc, quantization, xfer_func;
};
struct v4l2_subdev_route { u32 sink_pad, sink_stream, source_pad, source_stream, flags; };
struct v4l2_subdev_krouting {
  unsigned int len_routes;
  unsigned int num_routes;
  struct v4l2_subdev_route *routes;
};
#define SHIM_MAX_ROUTES 16
struct shim_stream_fmt { u32 pad, stream; struct v4l2_mbus_framefmt fmt; };
struct v4l2_subdev_state {
  struct v4l2_subdev_krouting routing;
  struct v4l2_subdev_route route_store[SHIM_MAX_ROUTES];
  struct shim_stream_fmt fmts[2 * SHIM_MAX_ROUTES];
  unsigned int nfmts;
};
struct v4l2_mbus_frame_desc_entry {
  u32 flags;
  u32 stream;
  u32 pixelcode;
  u32 length;
  union { struct { u8 vc; u8 dt; } csi2; } bus;
};
struct v4l2_mbus_frame_desc {
  u32 type;
  struct v4l2_mbus_frame_desc_entry entry[V4L2_FRAME_DESC_ENTRY_MAX];
  unsigned short num_entries;
};
struct v4l2_subdev_format { u32 which, pad, stream; struct v4l2_mbus_framefmt format; };
struct v4l2_subdev_client_info;
struct v4l2_subdev;
struct v4l2_subdev_pad_ops {
  int (*get_fmt) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state,
                  struct v4l2_subdev_format *format);
  int (*set_fmt) (struct v4l2_subdev *sd, const struct v4l2_subdev_client_info *ci,
                  struct v4l2_subdev_state *state, struct v4l2_subdev_format *format);
  const void *link_validate;
  int (*get_frame_desc) (struct v4l2_subdev *sd, unsigned int pad,
                         struct v4l2_mbus_frame_desc *fd);
  int (*set_routing) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state,
                      enum v4l2_subdev_format_whence which,
                      struct v4l2_subdev_krouting *route);
  int (*enable_streams) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state, u32 pad,
                         u64 streams_mask);
  int (*disable_streams) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state, u32 pad,
                          u64 streams_mask);
};
struct v4l2_subdev_ops { const struct v4l2_subdev_pad_ops *pad; };
struct v4l2_subdev_internal_ops {
  int (*init_state) (struct v4l2_subdev *sd, struct v4l2_subdev_state *state);
  int (*registered) (struct v4l2_subdev *sd);
};
struct v4l2_subdev {
  void *owner;
  struct device *dev;
  const struct v4l2_subdev_internal_ops *internal_ops;
  const struct v4l2_subdev_ops *ops;
  char name[V4L2_SUBDEV_NAME_SIZE];
  u32 flags;
  struct media_entity entity;
  struct v4l2_device *v4l2_dev;
  void *devdata;
};
#define v4l2_subdev_call(sd, o, f, ...) ({ \
  struct v4l2_subdev *__sd = (sd); int __r; \
  if (!__sd) __r = -ENODEV; \
  else if (!__sd->ops || !__sd->ops->o || !__sd->ops->o->f) __r = -ENOIOCTLCMD; \
  else __r = __sd->ops->o->f (__sd, ##__VA_ARGS__); \
  __r; })
#define v4l2_subdev_link_validate ((const void *) 0)
#define v4l2_subdev_link_validate_default ((const void *) 0)
static inline void v4l2_subdev_init (struct v4l2_subdev *sd, const struct v4l2_subdev_ops *ops)
{ sd->ops = ops; }
static inline void v4l2_set_subdevdata (struct v4l2_subdev *sd, void *p) { sd->devdata = p; }
static inline int v4l2_subdev_init_finalize (struct v4l2_subdev *sd) { (void) sd; return 0; }
static inline void v4l2_subdev_cleanup (struct v4l2_subdev *sd) { (void) sd; }
static inline int v4l2_device_register (struct device *d, struct v4l2_device *v)
{ (void) d; (void) v; return 0; }
static inline void v4l2_device_unregister (struct v4l2_device *v) { (void) v; }
static inline int v4l2_device_register_subdev (struct v4l2_device *v, struct v4l2_subdev *sd)
{ (void) v; sd->v4l2_dev = v; return 0; }
static inline void v4l2_device_unregister_subdev (struct v4l2_subdev *sd) { (void) sd; }

static inline struct v4l2_subdev_route *
shim_next_active_route (const struct v4l2_subdev_krouting *r, struct v4l2_subdev_route *route)
{
  route = route ? route + 1 : r->routes;
  for (; route < r->routes + r->num_routes; route++)
    if (route->flags & V4L2_SUBDEV_ROUTE_FL_ACTIVE)
      return route;
  return NULL;
}
#define for_each_active_route(routing, route) \
  for ((route) = NULL; ((route) = shim_next_active_route ((routing), (route))) != NULL; )

static inline struct v4l2_mbus_framefmt *
v4l2_subdev_state_get_format (struct v4l2_subdev_state *st, unsigned int pad, u32 stream)
{
  for (unsigned int i = 0; i < st->nfmts; i++)
    if (st->fmts[i].pad == pad && st->fmts[i].stream == stream)
      return &st->fmts[i].fmt;
  return NULL;
}
static inline struct v4l2_mbus_framefmt *
v4l2_subdev_state_get_opposite_stream_format (struct v4l2_subdev_state *st, u32 pad, u32 stream)
{
  for (unsigned int i = 0; i < st->routing.num_routes; i++) {
    struct v4l2_subdev_route *r = &st->routing.routes[i];
    if (!(r->flags & V4L2_SUBDEV_ROUTE_FL_ACTIVE))
      continue;
    if (r->sink_pad == pad && r->sink_stream == stream)
      return v4l2_subdev_state_get_format (st, r->source_pad, r->source_stream);
    if (r->source_pad == pad && r->source_stream == stream)
      return v4l2_subdev_state_get_format (st, r->sink_pad, r->sink_stream);
  }
  return NULL;
}
static inline int v4l2_subdev_get_fmt (struct v4l2_subdev *sd, struct v4l2_subdev_state *st,
                                       struct v4l2_subdev_format *format)
{
  (void) sd;
  struct v4l2_mbus_framefmt *f = v4l2_subdev_state_get_format (st, format->pad, format->stream);
  if (!f)
    return -EINVAL;
  format->format = *f;
  return 0;
}
static inline int v4l2_subdev_routing_validate (struct v4l2_subdev *sd,
                                                const struct v4l2_subdev_krouting *r, u32 flags)
{ (void) sd; (void) r; (void) flags; return 0; }
/* Copies the routing into the state and gives every routed (pad, stream) the
** default format, as the v4l2 core helper does. */
static inline int v4l2_subdev_set_routing_with_fmt (struct v4l2_subdev *sd,
                                                    struct v4l2_subdev_state *st,
                                                    const struct v4l2_subdev_krouting *r,
                                                    const struct v4l2_mbus_framefmt *fmt)
{
  (void) sd;
  if (r->num_routes > SHIM_MAX_ROUTES)
    return -E2BIG;
  memcpy (st->route_store, r->routes, r->num_routes * sizeof (*r->routes));
  st->routing.routes = st->route_store;
  st->routing.num_routes = r->num_routes;
  st->routing.len_routes = SHIM_MAX_ROUTES;
  st->nfmts = 0;
  for (unsigned int i = 0; i < r->num_routes; i++) {
    const struct v4l2_subdev_route *rt = &r->routes[i];
    st->fmts[st->nfmts].pad = rt->sink_pad;
    st->fmts[st->nfmts].stream = rt->sink_stream;
    st->fmts[st->nfmts++].fmt = *fmt;
    st->fmts[st->nfmts].pad = rt->source_pad;
    st->fmts[st->nfmts].stream = rt->source_stream;
    st->fmts[st->nfmts++].fmt = *fmt;
  }
  return 0;
}
static inline u64 v4l2_subdev_state_xlate_streams (const struct v4l2_subdev_state *st,
                                                   u32 pad0, u32 pad1, u64 *streams)
{
  u64 out = 0;
  for (unsigned int i = 0; i < st->routing.num_routes; i++) {
    const struct v4l2_subdev_route *r = &st->routing.routes[i];
    if (!(r->flags & V4L2_SUBDEV_ROUTE_FL_ACTIVE))
      continue;
    if (r->source_pad == pad0 && r->sink_pad == pad1 && r->source_stream < 64 &&
        (*streams & (1ULL << r->source_stream)) && r->sink_stream < 64)
      out |= 1ULL << r->sink_stream;
  }
  return out;
}
static int shim_remote_enable_ret, shim_remote_disable_ret;
static int shim_remote_enabled;
static inline int v4l2_subdev_enable_streams (struct v4l2_subdev *sd, u32 pad, u64 mask)
{
  (void) sd; (void) pad; (void) mask;
  if (shim_remote_enable_ret)
    return shim_remote_enable_ret;
  shim_remote_enabled++;
  return 0;
}
static inline int v4l2_subdev_disable_streams (struct v4l2_subdev *sd, u32 pad, u64 mask)
{
  (void) sd; (void) pad; (void) mask;
  if (shim_remote_disable_ret)
    return shim_remote_disable_ret;
  shim_remote_enabled--;
  return 0;
}

/* ---- v4l2 async ---- */
struct v4l2_async_connection { struct { struct fwnode_handle *fwnode; } match; };
struct v4l2_async_notifier;
struct v4l2_async_notifier_operations {
  int (*bound) (struct v4l2_async_notifier *n, struct v4l2_subdev *sd,
                struct v4l2_async_connection *asd);
  void (*unbind) (struct v4l2_async_notifier *n, struct v4l2_subdev *sd,
                  struct v4l2_async_connection *asd);
};
struct v4l2_async_notifier { const struct v4l2_async_notifier_operations *ops; };
static inline void v4l2_async_subdev_nf_init (struct v4l2_async_notifier *n, struct v4l2_subdev *sd)
{ (void) n; (void) sd; }
#define v4l2_async_nf_add_fwnode(n, f, type) ((type *) ERR_PTR (-ENODEV))
static inline int v4l2_async_nf_register (struct v4l2_async_notifier *n) { (void) n; return 0; }
static inline void v4l2_async_nf_unregister (struct v4l2_async_notifier *n) { (void) n; }
static inline void v4l2_async_nf_cleanup (struct v4l2_async_notifier *n) { (void) n; }
static inline int v4l2_async_register_subdev (struct v4l2_subdev *sd) { (void) sd; return 0; }
static inline void v4l2_async_unregister_subdev (struct v4l2_subdev *sd) { (void) sd; }

/* ---- VSP-X (media/vsp1.h) ---- */
struct vsp1_isp_buffer_desc { size_t size; void *cpu_addr; dma_addr_t dma_addr; };
struct vsp1_isp_job_desc {
  struct { unsigned int pairs; dma_addr_t mem; } config;
  struct { struct v4l2_pix_format_mplane fmt; dma_addr_t mem; } img;
  void *dl;
};
struct vsp1_vspx_frame_end { void (*vspx_frame_end) (void *data); void *frame_end_data; };
static struct vsp1_vspx_frame_end shim_vspx_fe;
static int shim_vspx_streaming;
static int shim_vsp_prepare_ret, shim_vsp_run_ret;
static long shim_vsp_jobs_prepared;   /* prepare minus release */
static long shim_vsp_jobs_run;
static struct vsp1_isp_job_desc *shim_vsp_running;
static inline int vsp1_isp_init (struct device *d) { (void) d; return 0; }
static inline struct device *vsp1_isp_get_bus_master (struct device *d) { return d; }
/* Exact-size malloc, so ASan sees any write past RISP_IO_PARAMS_BUF_SIZE. */
static inline int vsp1_isp_alloc_buffer (struct device *d, size_t size,
                                         struct vsp1_isp_buffer_desc *b)
{
  (void) d;
  b->cpu_addr = malloc (size);
  if (!b->cpu_addr)
    return -ENOMEM;
  b->size = size;
  b->dma_addr = (dma_addr_t) (uintptr_t) b->cpu_addr;
  return 0;
}
static inline void vsp1_isp_free_buffer (struct device *d, struct vsp1_isp_buffer_desc *b)
{ (void) d; free (b->cpu_addr); b->cpu_addr = NULL; }
static inline int vsp1_isp_start_streaming (struct device *d, struct vsp1_vspx_frame_end *fe)
{ (void) d; shim_vspx_fe = *fe; shim_vspx_streaming = 1; return 0; }
static inline void vsp1_isp_stop_streaming (struct device *d)
{ (void) d; shim_vspx_streaming = 0; }
static inline int vsp1_isp_job_prepare (struct device *d, struct vsp1_isp_job_desc *j)
{
  (void) d; (void) j;
  if (shim_vsp_prepare_ret)
    return shim_vsp_prepare_ret;
  shim_vsp_jobs_prepared++;
  return 0;
}
static inline int vsp1_isp_job_run (struct device *d, struct vsp1_isp_job_desc *j)
{
  (void) d;
  if (shim_vsp_run_ret)
    return shim_vsp_run_ret;
  shim_vsp_jobs_run++;
  shim_vsp_running = j;
  return 0;
}
static inline void vsp1_isp_job_release (struct device *d, struct vsp1_isp_job_desc *j)
{ (void) d; (void) j; shim_vsp_jobs_prepared--; }

/* ---- RPP-X1 (media/rppx1.h) ---- */
struct rppx1 { int dummy; };
typedef int (*rppx1_reg_write) (void *priv, u32 offset, u32 value);
/* The params hook: the test decides how many register writes a params
** buffer turns into (the real rppx1_params walks user-supplied blocks). */
static int (*shim_rpp_params_hook) (rppx1_reg_write write, void *priv);
static int shim_rpp_start_ret;
static inline struct rppx1 *rppx1_create (void __iomem *base, struct device *d)
{ (void) base; (void) d; return NULL; }
static inline void rppx1_destroy (struct rppx1 *r) { (void) r; }
static inline int rppx1_start (struct rppx1 *r, const struct v4l2_mbus_framefmt *in,
                               const struct v4l2_mbus_framefmt *hv,
                               const struct v4l2_mbus_framefmt *mv)
{ (void) r; (void) in; (void) hv; (void) mv; return shim_rpp_start_ret; }
static inline int rppx1_stop (struct rppx1 *r) { (void) r; return 0; }
static inline bool rppx1_interrupt (struct rppx1 *r, u32 *isc) { (void) r; (void) isc; return true; }
static inline int rppx1_params (struct rppx1 *r, struct vb2_buffer *vb, size_t max,
                                rppx1_reg_write write, void *priv)
{
  (void) r; (void) vb; (void) max;
  return shim_rpp_params_hook ? shim_rpp_params_hook (write, priv) : 0;
}
static inline void rppx1_stats_fill_isr (struct rppx1 *r, u32 isc, void *buf)
{ (void) r; (void) isc; (void) buf; }

/* ---- from drivers/media/v4l2-core/v4l2-common.c, compiled from the
** checkout at build time (see the Makefile's v4l2_bound_align_pinned.c) ---- */
void v4l_bound_align_image (u32 *w, unsigned int wmin, unsigned int wmax, unsigned int walign,
                            u32 *h, unsigned int hmin, unsigned int hmax, unsigned int halign,
                            unsigned int salign);

#endif
