/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/media/platform/atmel/atmel-isi.c: compiles the
** driver in this translation unit (its static functions become callable),
** provides a fake sensor subdev whose behaviour the test draws, and probes
** the driver the way the platform core + async notifier would. */
#ifndef H26_ISI_HARNESS_H
#define H26_ISI_HARNESS_H

#include "prelude_isi.h"
#include "drivers/media/platform/atmel/atmel-isi.c"

hegel_testcase *h_tc;
unsigned long jiffies;
u64 h_ktime;
u32 h_regs[0x80 / 4];
const struct vb2_mem_ops vb2_dma_contig_memops;
int h_pm_usage, h_pm_strict, h_mmio_suspended;

/* ---- device tree endpoint ---- */
static int h_bus_width = 8, h_parse_ret;
static unsigned int h_bus_flags;
static enum v4l2_mbus_type h_bus_type = V4L2_MBUS_PARALLEL;

int h_fwnode_parse (struct v4l2_fwnode_endpoint *ep)
{
  ep->bus_type = h_bus_type;
  ep->bus.parallel.bus_width = (unsigned char) h_bus_width;
  ep->bus.parallel.flags = h_bus_flags;
  return h_parse_ret;
}

/* ---- buffer completion log ---- */
#define H_MAX_DONE 512
static struct vb2_buffer *h_done_vb[H_MAX_DONE];
static int h_done_state[H_MAX_DONE];
static int h_ndone;
static void (*h_done_hook) (struct vb2_buffer *vb, int state);

void h_buffer_done (struct vb2_buffer *vb, int state)
{
  if (h_done_hook)
    h_done_hook (vb, state);
  if (h_ndone < H_MAX_DONE) {
    h_done_vb[h_ndone] = vb;
    h_done_state[h_ndone] = state;
  }
  h_ndone++;
}

/* ---- fake sensor ---- */
#define H_MAX_CODES 12
#define H_MAX_MODES 6
static u32 h_codes[H_MAX_CODES];
static int h_ncodes;
static int h_snap_modes;              /* 0: clamp to [min, max]; 1: nearest mode */
static u32 h_min_w = 1, h_min_h = 1, h_max_w = 2048, h_max_h = 2048;
static u32 h_mode_w[H_MAX_MODES], h_mode_h[H_MAX_MODES];
static int h_nmodes;
static int h_fse_fails;               /* enum_frame_size unsupported */
static int h_setfmt_calls;

static int h_enum_mbus_code (struct v4l2_subdev *sd, struct v4l2_subdev_state *st,
                             struct v4l2_subdev_mbus_code_enum *c)
{
  if (c->index >= (u32) h_ncodes)
    return -EINVAL;
  c->code = h_codes[c->index];
  return 0;
}

static int h_enum_frame_size (struct v4l2_subdev *sd, struct v4l2_subdev_state *st,
                              struct v4l2_subdev_frame_size_enum *f)
{
  if (h_fse_fails)
    return -ENOIOCTLCMD;
  if (h_snap_modes) {
    if (f->index >= (u32) h_nmodes)
      return -EINVAL;
    f->min_width = f->max_width = h_mode_w[f->index];
    f->min_height = f->max_height = h_mode_h[f->index];
    return 0;
  }
  if (f->index)
    return -EINVAL;
  f->min_width = h_min_w; f->max_width = h_max_w;
  f->min_height = h_min_h; f->max_height = h_max_h;
  return 0;
}

static u32 h_absdiff (u32 a, u32 b) { return a > b ? a - b : b - a; }

/* Like a typical sensor driver: clamp to its range, or pick the mode with
** the smallest |dw| + |dh| (v4l2_find_nearest_size's metric). */
static int h_set_fmt (struct v4l2_subdev *sd, const struct v4l2_subdev_client_info *ci,
                      struct v4l2_subdev_state *st, struct v4l2_subdev_format *f)
{
  struct v4l2_mbus_framefmt *m = &f->format;
  h_setfmt_calls++;
  if (h_snap_modes) {
    int best = 0;
    for (int i = 1; i < h_nmodes; i++)
      if (h_absdiff (h_mode_w[i], m->width) + h_absdiff (h_mode_h[i], m->height)
          < h_absdiff (h_mode_w[best], m->width) + h_absdiff (h_mode_h[best], m->height))
        best = i;
    m->width = h_mode_w[best];
    m->height = h_mode_h[best];
  } else {
    m->width = clamp (m->width, h_min_w, h_max_w);
    m->height = clamp (m->height, h_min_h, h_max_h);
  }
  m->field = V4L2_FIELD_NONE;
  return 0;
}

static int h_s_stream (struct v4l2_subdev *sd, int on) { return 0; }
static int h_s_power (struct v4l2_subdev *sd, int on) { return 0; }

static const struct v4l2_subdev_core_ops h_core_ops = { .s_power = h_s_power };
static const struct v4l2_subdev_video_ops h_video_ops = { .s_stream = h_s_stream };
static const struct v4l2_subdev_pad_ops h_pad_ops = {
  .enum_mbus_code = h_enum_mbus_code,
  .enum_frame_size = h_enum_frame_size,
  .set_fmt = h_set_fmt,
};
static const struct v4l2_subdev_ops h_sd_ops = { &h_core_ops, &h_video_ops, &h_pad_ops };
static struct v4l2_subdev h_sd = { &h_sd_ops, "fake-sensor", NULL };

/* The mbus codes the driver's isi_formats[] table knows about. */
static const u32 h_known_codes[] = {
  MEDIA_BUS_FMT_YUYV8_2X8, MEDIA_BUS_FMT_YVYU8_2X8, MEDIA_BUS_FMT_UYVY8_2X8,
  MEDIA_BUS_FMT_VYUY8_2X8, MEDIA_BUS_FMT_Y10_1X10,
};
/* ... and some it doesn't. */
static const u32 h_other_codes[] = {
  MEDIA_BUS_FMT_RGB565_2X8_LE, MEDIA_BUS_FMT_SBGGR8_1X8, MEDIA_BUS_FMT_Y8_1X8,
  MEDIA_BUS_FMT_JPEG_1X8,
};

static void h_reset (hegel_testcase *tc)
{
  h_tc = tc;
  jiffies = 0;
  h_ktime = 0;
  h_pm_usage = 0; h_pm_strict = 0; h_mmio_suspended = 0;
  memset (h_regs, 0, sizeof h_regs);
  h_bus_width = 8; h_parse_ret = 0; h_bus_flags = 0; h_bus_type = V4L2_MBUS_PARALLEL;
  h_ndone = 0;
  h_ncodes = 0; h_snap_modes = 0; h_nmodes = 0; h_fse_fails = 0; h_setfmt_calls = 0;
  h_min_w = h_min_h = 1; h_max_w = h_max_h = 2048;
}

/* Draw the sensor: its code list (at least one known code unless
** allow_none), and how it negotiates sizes.  max_dim bounds the sensor's
** own maximum size. */
static void h_draw_sensor (hegel_testcase *tc, bool allow_none, u32 max_dim)
{
  h_ncodes = hegel_draw_int (tc, allow_none ? 0 : 1, H_MAX_CODES);
  for (int i = 0; i < h_ncodes; i++)
    h_codes[i] = hegel_draw_bool (tc)
                   ? h_known_codes[hegel_draw_int (tc, 0, ARRAY_SIZE (h_known_codes) - 1)]
                   : h_other_codes[hegel_draw_int (tc, 0, ARRAY_SIZE (h_other_codes) - 1)];
  if (!allow_none) {
    bool any = false;
    for (int i = 0; i < h_ncodes; i++)
      for (size_t k = 0; k < ARRAY_SIZE (h_known_codes); k++)
        any |= h_codes[i] == h_known_codes[k];
    if (!any)
      h_codes[hegel_draw_int (tc, 0, h_ncodes - 1)] =
        h_known_codes[hegel_draw_int (tc, 0, ARRAY_SIZE (h_known_codes) - 1)];
  }
  h_snap_modes = hegel_draw_bool (tc);
  h_fse_fails = hegel_draw_bool (tc);
  if (h_snap_modes) {
    h_nmodes = hegel_draw_int (tc, 1, H_MAX_MODES);
    for (int i = 0; i < h_nmodes; i++) {
      h_mode_w[i] = (u32) hegel_draw_int (tc, 1, (int) max_dim);
      h_mode_h[i] = (u32) hegel_draw_int (tc, 1, (int) max_dim);
    }
  } else {
    h_min_w = (u32) hegel_draw_int (tc, 1, 64);
    h_min_h = (u32) hegel_draw_int (tc, 1, 64);
    h_max_w = (u32) hegel_draw_int (tc, (int) h_min_w, (int) max_dim);
    h_max_h = (u32) hegel_draw_int (tc, (int) h_min_h, (int) max_dim);
  }
}

static struct platform_device h_pdev;

/* Probe + bind + complete, as the platform core and async framework do.
** Returns the driver state; *complete_ret is notify_complete's result. */
static struct atmel_isi *h_probe (int *complete_ret)
{
  memset (&h_pdev, 0, sizeof h_pdev);
  int ret = atmel_isi_probe (&h_pdev);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct atmel_isi *isi = platform_get_drvdata (&h_pdev);
  ret = isi_graph_notify_bound (&isi->notifier, &h_sd, NULL);
  HEGEL_ASSERT (ret == 0, "bound failed: %d", ret);
  *complete_ret = isi_graph_notify_complete (&isi->notifier);
  return isi;
}

static int h_list_len (struct list_head *h)
{
  int n = 0;
  for (struct list_head *p = h->next; p != h && n < 1000; p = p->next)
    n++;
  return n;
}

static bool h_is_preview_fourcc (u32 f)
{
  return f == V4L2_PIX_FMT_RGB565 || f == V4L2_PIX_FMT_RGB32 || f == V4L2_PIX_FMT_Y16;
}

#endif
