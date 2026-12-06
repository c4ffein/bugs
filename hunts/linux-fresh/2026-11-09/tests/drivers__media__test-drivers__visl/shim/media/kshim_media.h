/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The slice of V4L2 / videobuf2 / mem2mem / TPG that visl uses, as small
** userspace models.  Struct layouts are ours (only the fields visl touches);
** the helper semantics follow the kernel's (vb2_get_num_buffers counts the
** bits set in bufs_bitmap, vb2_get_buffer tests the bit, vb2_find_buffer
** scans max_num_buffers for a copied timestamp, ...).  Every media/*.h
** shim includes this one. */
#ifndef KSHIM_MEDIA_H
#define KSHIM_MEDIA_H

#include <kshim.h>
#include <linux/videodev2.h>
#include <linux/list.h>
#include <linux/debugfs.h>
#include <linux/font.h>

struct device;
struct platform_device;

/* ---- files and the per-file handle ---- */
struct file { void * private_data; };

struct v4l2_m2m_ctx;
struct v4l2_ctrl_handler;
struct v4l2_fh {
  struct v4l2_m2m_ctx *      m2m_ctx;
  struct v4l2_ctrl_handler * ctrl_handler;
};
static inline struct v4l2_fh * file_to_v4l2_fh (struct file * f)
{
  return (struct v4l2_fh *) f->private_data;
}

/* ---- device ---- */
struct v4l2_device { char name[36]; };
struct video_device { int minor; };
#define v4l2_dbg(level, debug, dev, fmt, ...) \
  do { if ((debug) >= (level)) { (void) (dev); fprintf (stderr, fmt, ##__VA_ARGS__); } } while (0)
#define v4l2_err(dev, fmt, ...) \
  do { if (0) { (void) (dev); fprintf (stderr, fmt, ##__VA_ARGS__); } } while (0)

/* ---- media requests ---- */
struct media_request { struct list_head objects; };
struct media_request_object { struct list_head list; struct media_request * req; int is_buffer; };

/* ---- controls ---- */
struct v4l2_ctrl_handler { int error; };
struct v4l2_ctrl { u32 id; u32 elems; struct { void * p; } p_cur; };
struct v4l2_ctrl_config {
  u32 id;
  u32 type;
  s64 min, max;
  u64 step;
  s64 def;
  u32 dims[4];
};
static inline int v4l2_ctrl_request_setup (struct media_request * r, struct v4l2_ctrl_handler * h)
{
  (void) r; (void) h; return 0;
}
static inline void v4l2_ctrl_request_complete (struct media_request * r,
                                               struct v4l2_ctrl_handler * h)
{
  (void) r; (void) h;
}

/* ---- videobuf2 ---- */
#define VB2_MAX_PLANES 8
#define VB2_MMAP   (1 << 0)
#define VB2_DMABUF (1 << 4)
#define VB2_V4L2_FL_SUPPORTS_M2M_HOLD_CAPTURE_BUF (1 << 0)

enum vb2_buffer_state {
  VB2_BUF_STATE_DEQUEUED,
  VB2_BUF_STATE_IN_REQUEST,
  VB2_BUF_STATE_PREPARING,
  VB2_BUF_STATE_QUEUED,
  VB2_BUF_STATE_ACTIVE,
  VB2_BUF_STATE_DONE,
  VB2_BUF_STATE_ERROR,
};

struct vb2_plane {
  unsigned int bytesused;
  unsigned int length;
  unsigned int min_length;
  unsigned int data_offset;
};

struct vb2_queue;
struct vb2_buffer {
  struct vb2_queue *          vb2_queue;
  unsigned int                index;
  unsigned int                type;
  unsigned int                memory;
  unsigned int                num_planes;
  u64                         timestamp;
  unsigned int                copied_timestamp;
  enum vb2_buffer_state       state;
  struct media_request_object req_obj;
  struct vb2_plane            planes[VB2_MAX_PLANES];
  void *                      kshim_vaddr[VB2_MAX_PLANES];   /* plane memory */
};

struct vb2_v4l2_buffer {
  struct vb2_buffer    vb2_buf;
  __u32                flags;
  __u32                field;
  struct v4l2_timecode timecode;
  __u32                sequence;
  __s32                request_fd;
  bool                 is_held;
  struct vb2_plane     planes[VB2_MAX_PLANES];
};
#define to_vb2_v4l2_buffer(vb) container_of (vb, struct vb2_v4l2_buffer, vb2_buf)

struct v4l2_m2m_buffer { struct vb2_v4l2_buffer vb; struct list_head list; };

struct vb2_mem_ops { int dummy; };
struct vb2_ops {
  void * queue_setup, * buf_out_validate, * buf_prepare, * buf_queue,
       * start_streaming, * stop_streaming, * buf_request_complete;
};
static const struct vb2_mem_ops vb2_vmalloc_memops = { 0 };

struct vb2_queue {
  unsigned int               type;
  unsigned int               io_modes;
  void *                     drv_priv;
  unsigned int               buf_struct_size;
  const struct vb2_ops *     ops;
  const struct vb2_mem_ops * mem_ops;
  u32                        timestamp_flags;
  struct mutex *             lock;
  bool                       supports_requests;
  u32                        subsystem_flags;
  struct vb2_buffer **       bufs;
  unsigned long *            bufs_bitmap;
  unsigned int               max_num_buffers;
  int                        kshim_busy;
};

#define KSHIM_BITS_PER_LONG (8 * sizeof (unsigned long))
static inline int kshim_test_bit (unsigned int nr, const unsigned long * map)
{
  return (map[nr / KSHIM_BITS_PER_LONG] >> (nr % KSHIM_BITS_PER_LONG)) & 1UL;
}
static inline void kshim_set_bit (unsigned int nr, unsigned long * map)
{
  map[nr / KSHIM_BITS_PER_LONG] |= 1UL << (nr % KSHIM_BITS_PER_LONG);
}

/* As the kernel: the number of buffers is the weight of the bitmap. */
static inline unsigned int vb2_get_num_buffers (struct vb2_queue * q)
{
  unsigned int i, n = 0;
  if (!q->bufs_bitmap)
    return 0;
  for (i = 0; i < q->max_num_buffers; i++)
    n += kshim_test_bit (i, q->bufs_bitmap);
  return n;
}
static inline struct vb2_buffer * vb2_get_buffer (struct vb2_queue * q, unsigned int index)
{
  if (!q->bufs)
    return NULL;
  if (index >= q->max_num_buffers)
    return NULL;
  if (kshim_test_bit (index, q->bufs_bitmap))
    return q->bufs[index];
  return NULL;
}
static inline struct vb2_buffer * vb2_find_buffer (struct vb2_queue * q, u64 timestamp)
{
  unsigned int i;
  for (i = 0; i < q->max_num_buffers; i++) {
    struct vb2_buffer * vb = vb2_get_buffer (q, i);
    if (!vb)
      continue;
    if (vb->copied_timestamp && vb->timestamp == timestamp)
      return vb;
  }
  return NULL;
}
static inline void * vb2_plane_vaddr (struct vb2_buffer * vb, unsigned int p)
{
  if (p >= vb->num_planes)
    return NULL;
  return vb->kshim_vaddr[p];
}
static inline void * vb2_get_drv_priv (struct vb2_queue * q) { return q->drv_priv; }
static inline unsigned long vb2_plane_size (struct vb2_buffer * vb, unsigned int p)
{
  return p < vb->num_planes ? vb->planes[p].length : 0;
}
static inline void vb2_set_plane_payload (struct vb2_buffer * vb, unsigned int p,
                                          unsigned long size)
{
  if (p < vb->num_planes)
    vb->planes[p].bytesused = (unsigned int) size;
}
static inline unsigned long vb2_get_plane_payload (struct vb2_buffer * vb, unsigned int p)
{
  return p < vb->num_planes ? vb->planes[p].bytesused : 0;
}
static inline bool vb2_is_busy (struct vb2_queue * q) { return q->kshim_busy != 0; }
static inline int vb2_queue_init (struct vb2_queue * q) { (void) q; return 0; }
static inline bool vb2_request_object_is_buffer (struct media_request_object * o)
{
  return o->is_buffer;
}
static inline unsigned int vb2_request_buffer_cnt (struct media_request * r)
{
  struct media_request_object * o;
  unsigned int n = 0;
  list_for_each_entry (o, &r->objects, list)
    n += o->is_buffer ? 1 : 0;
  return n;
}
static inline int vb2_request_validate (struct media_request * r) { (void) r; return 0; }

/* ---- mem2mem ---- */
struct v4l2_m2m_queue_ctx { struct vb2_queue q; };
struct v4l2_m2m_ctx {
  struct v4l2_m2m_queue_ctx cap_q_ctx;
  struct v4l2_m2m_queue_ctx out_q_ctx;
  struct vb2_v4l2_buffer *  kshim_src;    /* what next_src_buf returns */
  struct vb2_v4l2_buffer *  kshim_dst;
  int                       kshim_jobs_finished;
  enum vb2_buffer_state     kshim_last_state;
};
struct v4l2_m2m_dev { int dummy; };

static inline struct vb2_v4l2_buffer * v4l2_m2m_next_src_buf (struct v4l2_m2m_ctx * c)
{
  return c->kshim_src;
}
static inline struct vb2_v4l2_buffer * v4l2_m2m_next_dst_buf (struct v4l2_m2m_ctx * c)
{
  return c->kshim_dst;
}
static inline struct vb2_v4l2_buffer * v4l2_m2m_src_buf_remove (struct v4l2_m2m_ctx * c)
{
  (void) c; return NULL;
}
static inline struct vb2_v4l2_buffer * v4l2_m2m_dst_buf_remove (struct v4l2_m2m_ctx * c)
{
  (void) c; return NULL;
}
static inline void v4l2_m2m_buf_done (struct vb2_v4l2_buffer * b, enum vb2_buffer_state s)
{
  (void) b; (void) s;
}
static inline void v4l2_m2m_buf_queue (struct v4l2_m2m_ctx * c, struct vb2_v4l2_buffer * b)
{
  (void) c; (void) b;
}
static inline struct vb2_queue * v4l2_m2m_get_vq (struct v4l2_m2m_ctx * c, unsigned int type)
{
  return V4L2_TYPE_IS_OUTPUT (type) ? &c->out_q_ctx.q : &c->cap_q_ctx.q;
}
/* As the kernel: timestamp, field, timecode flags travel OUTPUT -> CAPTURE. */
static inline void v4l2_m2m_buf_copy_metadata (const struct vb2_v4l2_buffer * out,
                                               struct vb2_v4l2_buffer * cap)
{
  cap->vb2_buf.timestamp = out->vb2_buf.timestamp;
  cap->field = out->field;
  cap->vb2_buf.copied_timestamp = 1;
}
static inline void v4l2_m2m_buf_done_and_job_finish (struct v4l2_m2m_dev * d,
                                                     struct v4l2_m2m_ctx * c,
                                                     enum vb2_buffer_state s)
{
  (void) d;
  c->kshim_jobs_finished++;
  c->kshim_last_state = s;
}

/* ---- ioctl ops: visl only builds the table ---- */
struct v4l2_ioctl_ops {
  void * vidioc_querycap, * vidioc_enum_framesizes,
       * vidioc_enum_fmt_vid_cap, * vidioc_g_fmt_vid_cap_mplane,
       * vidioc_try_fmt_vid_cap_mplane, * vidioc_s_fmt_vid_cap_mplane,
       * vidioc_enum_fmt_vid_out, * vidioc_g_fmt_vid_out_mplane,
       * vidioc_try_fmt_vid_out_mplane, * vidioc_s_fmt_vid_out_mplane,
       * vidioc_reqbufs, * vidioc_querybuf, * vidioc_qbuf, * vidioc_dqbuf,
       * vidioc_prepare_buf, * vidioc_create_bufs, * vidioc_expbuf,
       * vidioc_remove_bufs, * vidioc_streamon, * vidioc_streamoff,
       * vidioc_decoder_cmd, * vidioc_try_decoder_cmd,
       * vidioc_subscribe_event, * vidioc_unsubscribe_event;
};
#define v4l2_m2m_ioctl_reqbufs                   NULL
#define v4l2_m2m_ioctl_querybuf                  NULL
#define v4l2_m2m_ioctl_qbuf                      NULL
#define v4l2_m2m_ioctl_dqbuf                     NULL
#define v4l2_m2m_ioctl_prepare_buf               NULL
#define v4l2_m2m_ioctl_create_bufs               NULL
#define v4l2_m2m_ioctl_expbuf                    NULL
#define v4l2_m2m_ioctl_remove_bufs               NULL
#define v4l2_m2m_ioctl_streamon                  NULL
#define v4l2_m2m_ioctl_streamoff                 NULL
#define v4l2_m2m_ioctl_stateless_decoder_cmd     NULL
#define v4l2_m2m_ioctl_stateless_try_decoder_cmd NULL
#define v4l2_ctrl_subscribe_event                NULL
#define v4l2_event_unsubscribe                   NULL

/* ---- v4l2-common helpers visl-video calls (models) ---- */
/* clamp, round up to the step, clamp again (the kernel's clamp_roundup). */
static inline u32 kshim_clamp_roundup (u32 x, u32 lo, u32 hi, u32 step)
{
  u64 v = x < lo ? lo : (x > hi ? hi : x);
  if (step > 1)
    v = (v + step - 1) / step * step;
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return (u32) v;
}
static inline void v4l2_apply_frmsize_constraints (u32 * w, u32 * h,
                                                   const struct v4l2_frmsize_stepwise * f)
{
  if (!f)
    return;
  *w = kshim_clamp_roundup (*w, f->min_width, f->max_width, f->step_width);
  *h = kshim_clamp_roundup (*h, f->min_height, f->max_height, f->step_height);
}
/* Single-buffer 4:2:0 layouts only (what visl decodes to). */
static inline int v4l2_fill_pixfmt_mp (struct v4l2_pix_format_mplane * p, u32 fourcc,
                                       u32 w, u32 h)
{
  u32 bpp;
  u64 luma, chroma;
  if (fourcc == V4L2_PIX_FMT_NV12 || fourcc == V4L2_PIX_FMT_YUV420)
    bpp = 1;
  else if (fourcc == V4L2_PIX_FMT_P010)
    bpp = 2;
  else
    return -EINVAL;
  p->width = w;
  p->height = h;
  p->pixelformat = fourcc;
  p->num_planes = 1;
  memset (p->plane_fmt, 0, sizeof p->plane_fmt);
  luma = (u64) w * bpp * h;
  chroma = 2 * ((u64) ((w + 1) / 2) * bpp) * ((h + 1) / 2);
  p->plane_fmt[0].bytesperline = w * bpp;
  p->plane_fmt[0].sizeimage = (u32) (luma + chroma);
  return 0;
}

/* ---- test pattern generator ----
** visl only lays text over the frame: the model records every line handed
** to tpg_gen_text (copied, so an out-of-bounds string shows up under ASan),
** and tracks allocation so a use of a freed TPG is caught. */
#define TPG_MAX_PLANES 3
enum tpg_pattern { TPG_PAT_75_COLORBAR = 1 };
typedef __u64 kshim_std_id;

struct tpg_data {
  unsigned int buffers;
  unsigned int planes;
  bool         interleaved;
  u32          bytesperline[TPG_MAX_PLANES];
  u32          buf_height;
  u8           vdownsampling[TPG_MAX_PLANES];
  u32          fourcc;
  int          alloced;
};

#define KSHIM_TEXT_LINES 512
#define KSHIM_TEXT_LEN   4096
extern char kshim_text[KSHIM_TEXT_LINES][KSHIM_TEXT_LEN];
extern int  kshim_text_n;
extern int  kshim_tpg_use_after_free;

static inline unsigned tpg_g_buffers (const struct tpg_data * t) { return t->buffers; }
static inline unsigned tpg_g_planes (const struct tpg_data * t)
{
  return t->interleaved ? 1 : t->planes;
}
static inline void tpg_gen_text (const struct tpg_data * t, u8 * basep[TPG_MAX_PLANES][2],
                                 int y, int x, const char * text)
{
  size_t l = strlen (text);         /* reads the whole string: ASan sees overruns */
  (void) basep; (void) y; (void) x;
  if (!t->alloced)
    kshim_tpg_use_after_free = 1;
  if (kshim_text_n < KSHIM_TEXT_LINES) {
    if (l >= KSHIM_TEXT_LEN)
      l = KSHIM_TEXT_LEN - 1;
    memcpy (kshim_text[kshim_text_n], text, l);
    kshim_text[kshim_text_n][l] = 0;
    kshim_text_n++;
  }
}
static inline void tpg_calc_text_basep (struct tpg_data * t, u8 * basep[TPG_MAX_PLANES][2],
                                        unsigned p, u8 * vbuf)
{
  (void) t;
  basep[p][0] = vbuf;
  basep[p][1] = vbuf;
}
static inline void tpg_fill_plane_buffer (struct tpg_data * t, kshim_std_id std, unsigned p,
                                          u8 * vbuf)
{
  (void) std; (void) p; (void) vbuf;
  if (!t->alloced)
    kshim_tpg_use_after_free = 1;
}
static inline void tpg_init (struct tpg_data * t, unsigned w, unsigned h)
{
  (void) w; (void) h;
  memset (t, 0, sizeof *t);
  t->buffers = 1;
  t->planes = 1;
  t->vdownsampling[0] = t->vdownsampling[1] = t->vdownsampling[2] = 1;
}
extern int kshim_tpg_alloc_fail;
static inline int tpg_alloc (struct tpg_data * t, unsigned max_w)
{
  (void) max_w;
  if (kshim_tpg_alloc_fail)
    return -ENOMEM;
  t->alloced = 1;
  return 0;
}
static inline void tpg_free (struct tpg_data * t) { t->alloced = 0; }
static inline void tpg_set_font (const void * f) { (void) f; }
/* As the TPG: NV12 and YUV420 are known (2 and 3 planes in one buffer),
** P010 and anything else is refused. */
static inline bool tpg_s_fourcc (struct tpg_data * t, u32 fourcc)
{
  t->fourcc = fourcc;
  if (fourcc == V4L2_PIX_FMT_NV12) {
    t->planes = 2; t->buffers = 1; t->vdownsampling[1] = 2;
    return true;
  }
  if (fourcc == V4L2_PIX_FMT_YUV420) {
    t->planes = 3; t->buffers = 1; t->vdownsampling[1] = t->vdownsampling[2] = 2;
    return true;
  }
  return false;
}
static inline void tpg_reset_source (struct tpg_data * t, unsigned w, unsigned h, u32 field)
{
  unsigned i;
  (void) field;
  t->buf_height = h;
  for (i = 0; i < TPG_MAX_PLANES; i++)
    t->bytesperline[i] = w;
}
static inline void tpg_s_pattern (struct tpg_data * t, enum tpg_pattern p) { (void) t; (void) p; }
static inline void tpg_s_field (struct tpg_data * t, unsigned f, bool alt)
{
  (void) t; (void) f; (void) alt;
}
static inline void tpg_s_colorspace (struct tpg_data * t, u32 v) { (void) t; (void) v; }
static inline void tpg_s_ycbcr_enc (struct tpg_data * t, u32 v) { (void) t; (void) v; }
static inline void tpg_s_quantization (struct tpg_data * t, u32 v) { (void) t; (void) v; }
static inline void tpg_s_xfer_func (struct tpg_data * t, u32 v) { (void) t; (void) v; }

#endif /* KSHIM_MEDIA_H */
