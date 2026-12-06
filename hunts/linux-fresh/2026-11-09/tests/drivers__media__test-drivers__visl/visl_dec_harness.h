/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/media/test-drivers/visl/visl-dec.c.
**
** The kernel file is #included (so its static helpers are reachable) with
** the shim directory first on the include path.  Never include this and
** visl_video_harness.h in the same test: visl-debugfs.h has no include
** guard and both .c files include it.
**
** What the harness provides:
**  - visl_find_control_data (visl-core.c's lookup, here a small id table),
**  - a visl_ctx with an OUTPUT and a CAPTURE vb2 queue (max_num_buffers 32,
**    vb2's default) populated from draws: dense (indices 0..n-1) or sparse
**    (any subset, as after VIDIOC_REMOVE_BUFS),
**  - per-codec control payloads, allocated at their exact size with malloc
**    so ASan sees reads past them. */
#ifndef VISL_DEC_HARNESS_H
#define VISL_DEC_HARNESS_H

#include "visl-dec.c"
#include "visl_globals.h"

#define VH_MAX_BUFS 32          /* VB2_MAX_FRAME, vb2's default max_num_buffers */

/* ---- controls: visl-core.c's visl_find_control_data, as a table ---- */
struct vh_ctrl { u32 id; void * p; };
static struct vh_ctrl vh_ctrls[16];
static int vh_nctrls;

void * visl_find_control_data (struct visl_ctx * ctx, u32 id)
{
  int i;
  (void) ctx;
  for (i = 0; i < vh_nctrls; i++)
    if (vh_ctrls[i].id == id)
      return vh_ctrls[i].p;
  return NULL;
}

static void * vh_add_ctrl (u32 id, size_t size)
{
  void * p = calloc (1, size);
  if (!p)
    abort ();
  vh_ctrls[vh_nctrls].id = id;
  vh_ctrls[vh_nctrls].p = p;
  vh_nctrls++;
  return p;
}

/* ---- queues and buffers ---- */
static void vh_queue_init (hegel_testcase * tc, struct vb2_queue * q, unsigned type)
{
  q->type = type;
  q->max_num_buffers = VH_MAX_BUFS;
  q->bufs = hegel_alloc (tc, VH_MAX_BUFS * sizeof (*q->bufs));
  q->bufs_bitmap = hegel_alloc (tc, sizeof (unsigned long) *
                                ((VH_MAX_BUFS + KSHIM_BITS_PER_LONG - 1) / KSHIM_BITS_PER_LONG));
}

/* A buffer as vb2 allocates it for an m2m driver: a v4l2_m2m_buffer
** (buf_struct_size), planes backed by memory.  Not added to any queue. */
static struct vb2_v4l2_buffer * vh_buffer_new (hegel_testcase * tc, struct vb2_queue * q,
                                               unsigned index, unsigned num_planes)
{
  struct v4l2_m2m_buffer * mb = hegel_alloc (tc, sizeof (*mb));
  struct vb2_v4l2_buffer * vb = &mb->vb;
  unsigned p;
  vb->vb2_buf.vb2_queue = q;
  vb->vb2_buf.index = index;
  vb->vb2_buf.type = q ? q->type : 0;
  vb->vb2_buf.memory = V4L2_MEMORY_MMAP;
  vb->vb2_buf.num_planes = num_planes;
  vb->request_fd = -1;
  for (p = 0; p < num_planes; p++) {
    vb->vb2_buf.planes[p].length = 4096;
    vb->planes[p].length = 4096;
    vb->vb2_buf.kshim_vaddr[p] = hegel_alloc (tc, 4096);
  }
  return vb;
}

static void vh_queue_insert (struct vb2_queue * q, struct vb2_v4l2_buffer * vb)
{
  q->bufs[vb->vb2_buf.index] = &vb->vb2_buf;
  kshim_set_bit (vb->vb2_buf.index, q->bufs_bitmap);
}

/* Draw which indices of a queue hold a buffer.  Dense: 0..n-1 (REQBUFS /
** CREATE_BUFS only); sparse: any subset of 0..31 (after REMOVE_BUFS). */
static uint32_t vh_draw_index_mask (hegel_testcase * tc, int max_bufs)
{
  if (HEGEL_DRAW_BOOL ()) {
    int n = hegel_draw_int (tc, 0, max_bufs);
    return n >= 32 ? 0xffffffffu : ((1u << n) - 1);
  }
  return (uint32_t) hegel_draw_u64 (tc, 0, max_bufs >= 32 ? 0xffffffffu
                                             : ((1u << max_bufs) - 1));
}

/* Populate a queue with buffers at the indices of mask, each with drawn
** state, timestamp and plane fields.  ts_max bounds the timestamps. */
static void vh_queue_populate (hegel_testcase * tc, struct vb2_queue * q, uint32_t mask,
                               unsigned num_planes, u64 ts_max)
{
  unsigned i, p;
  for (i = 0; i < VH_MAX_BUFS; i++) {
    struct vb2_v4l2_buffer * vb;
    if (!(mask & (1u << i)))
      continue;
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    vb = vh_buffer_new (tc, q, i, num_planes);
    vb->vb2_buf.state = (enum vb2_buffer_state) hegel_draw_int (tc, VB2_BUF_STATE_DEQUEUED,
                                                                VB2_BUF_STATE_ERROR);
    vb->vb2_buf.timestamp = hegel_draw_u64 (tc, 0, ts_max);
    vb->vb2_buf.copied_timestamp = HEGEL_DRAW_BOOL ();
    vb->is_held = HEGEL_DRAW_BOOL ();
    vb->request_fd = hegel_draw_int (tc, -1, 1023);
    for (p = 0; p < num_planes; p++) {
      vb->planes[p].length = hegel_draw_int (tc, 0, INT_MAX);
      vb->planes[p].bytesused = hegel_draw_int (tc, 0, INT_MAX);
      vb->planes[p].data_offset = hegel_draw_int (tc, 0, INT_MAX);
    }
    vh_queue_insert (q, vb);
    hegel_stop_span (tc, 0);
  }
}

/* ---- context ---- */
static const u32 vh_codec_fourcc[] = {
  [VISL_CODEC_NONE]  = 0,
  [VISL_CODEC_FWHT]  = V4L2_PIX_FMT_FWHT_STATELESS,
  [VISL_CODEC_MPEG2] = V4L2_PIX_FMT_MPEG2_SLICE,
  [VISL_CODEC_VP8]   = V4L2_PIX_FMT_VP8_FRAME,
  [VISL_CODEC_VP9]   = V4L2_PIX_FMT_VP9_FRAME,
  [VISL_CODEC_H264]  = V4L2_PIX_FMT_H264_SLICE,
  [VISL_CODEC_HEVC]  = V4L2_PIX_FMT_HEVC_SLICE,
  [VISL_CODEC_AV1]   = V4L2_PIX_FMT_AV1_FRAME,
};

/* A context as visl_open + S_FMT leave it: coded format with one plane,
** a decoded NV12 / YUV420 format, an allocated TPG for it, an exact-size
** tpg_str_buf (visl_open kzallocs TPG_STR_BUF_SZ). */
static struct visl_ctx * vh_ctx_new (hegel_testcase * tc, enum visl_codec codec)
{
  struct visl_dev * dev = hegel_alloc (tc, sizeof (*dev));
  struct visl_ctx * ctx = hegel_alloc (tc, sizeof (*ctx));
  struct v4l2_m2m_ctx * m2m = hegel_alloc (tc, sizeof (*m2m));
  struct v4l2_pix_format_mplane * cf = &ctx->coded_fmt.fmt.pix_mp;
  struct v4l2_pix_format_mplane * df = &ctx->decoded_fmt.fmt.pix_mp;
  u32 w, h;

  ctx->dev = dev;
  ctx->fh.m2m_ctx = m2m;
  ctx->fh.ctrl_handler = &ctx->hdl;
  ctx->current_codec = codec;
  vh_queue_init (tc, &m2m->out_q_ctx.q, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
  vh_queue_init (tc, &m2m->cap_q_ctx.q, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
  ctx->tpg_str_buf = calloc (1, TPG_STR_BUF_SZ);

  w = hegel_draw_int (tc, 16, 4096);
  h = hegel_draw_int (tc, 16, 2304);
  ctx->coded_fmt.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
  cf->pixelformat = vh_codec_fourcc[codec];
  cf->width = w;
  cf->height = h;
  cf->num_planes = 1;
  cf->plane_fmt[0].sizeimage = hegel_draw_int (tc, 1, INT_MAX);
  cf->field = V4L2_FIELD_NONE;

  ctx->decoded_fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
  df->pixelformat = HEGEL_DRAW_BOOL () ? V4L2_PIX_FMT_YUV420 : V4L2_PIX_FMT_NV12;
  df->width = w;
  df->height = h;
  df->num_planes = 1;
  df->plane_fmt[0].bytesperline = w;
  df->plane_fmt[0].sizeimage = w * h * 3 / 2;
  df->field = V4L2_FIELD_NONE;

  tpg_init (&ctx->tpg, w, h);
  tpg_alloc (&ctx->tpg, w);
  tpg_s_fourcc (&ctx->tpg, df->pixelformat);
  tpg_reset_source (&ctx->tpg, w, h, df->field);
  return ctx;
}

/* Draw a reference timestamp: often one a CAPTURE buffer carries (so the
** vb2 lookup hits), otherwise anything up to ts_max. */
static u64 vh_draw_ref_ts (hegel_testcase * tc, struct vb2_queue * cap_q, u64 ts_max)
{
  if (HEGEL_DRAW_BOOL ()) {
    unsigned i = hegel_draw_int (tc, 0, VH_MAX_BUFS - 1);
    struct vb2_buffer * vb = vb2_get_buffer (cap_q, i);
    if (vb)
      return vb->timestamp;
  }
  return hegel_draw_u64 (tc, 0, ts_max);
}

/* Register every control visl_device_run looks up for codec, zeroed, with
** the reference timestamps visl_get_ref_frames reads drawn (AV1:
** ref_frame_idx drawn in 0..7, the range the AV1 spec gives it). */
static struct visl_run vh_controls_new (hegel_testcase * tc, struct visl_ctx * ctx,
                                        enum visl_codec codec, u64 ts_max)
{
  struct vb2_queue * cap_q = &ctx->fh.m2m_ctx->cap_q_ctx.q;
  struct visl_run run;
  unsigned i;
  memset (&run, 0, sizeof run);
  vh_nctrls = 0;
  switch (codec) {
  case VISL_CODEC_NONE:
    break;
  case VISL_CODEC_FWHT: {
    struct v4l2_ctrl_fwht_params * p =
      vh_add_ctrl (V4L2_CID_STATELESS_FWHT_PARAMS, sizeof (*p));
    p->backward_ref_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    run.fwht.params = p;
    break;
  }
  case VISL_CODEC_MPEG2: {
    struct v4l2_ctrl_mpeg2_picture * pic;
    run.mpeg2.seq = vh_add_ctrl (V4L2_CID_STATELESS_MPEG2_SEQUENCE,
                                 sizeof (struct v4l2_ctrl_mpeg2_sequence));
    pic = vh_add_ctrl (V4L2_CID_STATELESS_MPEG2_PICTURE, sizeof (*pic));
    pic->backward_ref_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    pic->forward_ref_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    run.mpeg2.pic = pic;
    run.mpeg2.quant = vh_add_ctrl (V4L2_CID_STATELESS_MPEG2_QUANTISATION,
                                   sizeof (struct v4l2_ctrl_mpeg2_quantisation));
    break;
  }
  case VISL_CODEC_VP8: {
    struct v4l2_ctrl_vp8_frame * f = vh_add_ctrl (V4L2_CID_STATELESS_VP8_FRAME, sizeof (*f));
    f->last_frame_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    f->golden_frame_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    f->alt_frame_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    run.vp8.frame = f;
    break;
  }
  case VISL_CODEC_VP9: {
    struct v4l2_ctrl_vp9_frame * f = vh_add_ctrl (V4L2_CID_STATELESS_VP9_FRAME, sizeof (*f));
    f->last_frame_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    f->golden_frame_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    f->alt_frame_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    run.vp9.frame = f;
    run.vp9.probs = vh_add_ctrl (V4L2_CID_STATELESS_VP9_COMPRESSED_HDR,
                                 sizeof (struct v4l2_ctrl_vp9_compressed_hdr));
    break;
  }
  case VISL_CODEC_H264: {
    struct v4l2_ctrl_h264_decode_params * d;
    run.h264.sps = vh_add_ctrl (V4L2_CID_STATELESS_H264_SPS, sizeof (struct v4l2_ctrl_h264_sps));
    run.h264.pps = vh_add_ctrl (V4L2_CID_STATELESS_H264_PPS, sizeof (struct v4l2_ctrl_h264_pps));
    run.h264.sm = vh_add_ctrl (V4L2_CID_STATELESS_H264_SCALING_MATRIX,
                               sizeof (struct v4l2_ctrl_h264_scaling_matrix));
    run.h264.spram = vh_add_ctrl (V4L2_CID_STATELESS_H264_SLICE_PARAMS,
                                  sizeof (struct v4l2_ctrl_h264_slice_params));
    d = vh_add_ctrl (V4L2_CID_STATELESS_H264_DECODE_PARAMS, sizeof (*d));
    for (i = 0; i < ARRAY_SIZE (d->dpb); i++)
      d->dpb[i].reference_ts = vh_draw_ref_ts (tc, cap_q, ts_max);
    d->pic_order_cnt_lsb = hegel_draw_int (tc, 0, 0xffff);
    run.h264.dpram = d;
    run.h264.pwht = vh_add_ctrl (V4L2_CID_STATELESS_H264_PRED_WEIGHTS,
                                 sizeof (struct v4l2_ctrl_h264_pred_weights));
    break;
  }
  case VISL_CODEC_HEVC: {
    struct v4l2_ctrl_hevc_decode_params * d;
    run.hevc.sps = vh_add_ctrl (V4L2_CID_STATELESS_HEVC_SPS, sizeof (struct v4l2_ctrl_hevc_sps));
    run.hevc.pps = vh_add_ctrl (V4L2_CID_STATELESS_HEVC_PPS, sizeof (struct v4l2_ctrl_hevc_pps));
    run.hevc.spram = vh_add_ctrl (V4L2_CID_STATELESS_HEVC_SLICE_PARAMS,
                                  sizeof (struct v4l2_ctrl_hevc_slice_params));
    run.hevc.sm = vh_add_ctrl (V4L2_CID_STATELESS_HEVC_SCALING_MATRIX,
                               sizeof (struct v4l2_ctrl_hevc_scaling_matrix));
    d = vh_add_ctrl (V4L2_CID_STATELESS_HEVC_DECODE_PARAMS, sizeof (*d));
    for (i = 0; i < ARRAY_SIZE (d->dpb); i++)
      d->dpb[i].timestamp = vh_draw_ref_ts (tc, cap_q, ts_max);
    d->pic_order_cnt_val = hegel_draw_int (tc, INT_MIN, INT_MAX);
    run.hevc.dpram = d;
    run.hevc.rps_lt = vh_add_ctrl (V4L2_CID_STATELESS_HEVC_EXT_SPS_LT_RPS,
                                   sizeof (struct v4l2_ctrl_hevc_ext_sps_lt_rps));
    run.hevc.rps_st = vh_add_ctrl (V4L2_CID_STATELESS_HEVC_EXT_SPS_ST_RPS,
                                   sizeof (struct v4l2_ctrl_hevc_ext_sps_st_rps));
    break;
  }
  case VISL_CODEC_AV1: {
    struct v4l2_ctrl_av1_frame * f;
    run.av1.seq = vh_add_ctrl (V4L2_CID_STATELESS_AV1_SEQUENCE,
                               sizeof (struct v4l2_ctrl_av1_sequence));
    f = vh_add_ctrl (V4L2_CID_STATELESS_AV1_FRAME, sizeof (*f));
    for (i = 0; i < ARRAY_SIZE (f->reference_frame_ts); i++)
      f->reference_frame_ts[i] = vh_draw_ref_ts (tc, cap_q, ts_max);
    for (i = 0; i < ARRAY_SIZE (f->ref_frame_idx); i++)
      f->ref_frame_idx[i] = (s8) hegel_draw_int (tc, 0, 7);
    run.av1.frame = f;
    run.av1.tge = vh_add_ctrl (V4L2_CID_STATELESS_AV1_TILE_GROUP_ENTRY,
                               sizeof (struct v4l2_ctrl_av1_tile_group_entry));
    run.av1.grain = vh_add_ctrl (V4L2_CID_STATELESS_AV1_FILM_GRAIN,
                                 sizeof (struct v4l2_ctrl_av1_film_grain));
    break;
  }
  }
  return run;
}

/* ---- text helpers ---- */
/* Copy line number k (0-based) of text into out; returns 0 if absent. */
static int vh_line (const char * text, int k, char * out, size_t cap)
{
  const char * s = text;
  while (k-- > 0) {
    s = strchr (s, '\n');
    if (!s)
      return 0;
    s++;
  }
  if (!*s)
    return 0;
  {
    const char * e = strchr (s, '\n');
    size_t l = e ? (size_t) (e - s) : strlen (s);
    if (l >= cap)
      l = cap - 1;
    memcpy (out, s, l);
    out[l] = 0;
  }
  return 1;
}

/* Index of the first CAPTURE buffer vb2_find_buffer would return, or -1:
** the model of the lookup visl prints as "vb2_idx". */
static int vh_model_find (struct vb2_queue * q, u64 ts)
{
  unsigned i;
  for (i = 0; i < q->max_num_buffers; i++) {
    struct vb2_buffer * vb = vb2_get_buffer (q, i);
    if (vb && vb->copied_timestamp && vb->timestamp == ts)
      return (int) vb->index;
  }
  return -1;
}

#endif
