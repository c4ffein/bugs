/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* isi_try_fmt (drivers/media/platform/atmel/atmel-isi.c), reached through
** VIDIOC_TRY_FMT (isi_try_fmt_vid_cap), against a drawn sensor.
**
** Properties of a successful TRY_FMT (V4L2 spec + the driver's own
** "Limit to Atmel ISI hardware capabilities" comment):
**  - pixelformat is one of the formats the driver enumerates; a requested
**    format the driver supports is kept;
**  - 1 <= width <= MAX_SUPPORT_WIDTH (2048), 1 <= height <= 2048;
**  - field is NONE, bytesperline == width * bpp and
**    sizeimage == bytesperline * height, exactly (no u32 wrap).
**
** Two runs.  "sensor within ISI limits": sensor sizes <= 2048, expected
** green.  "sensor larger than ISI": sensor sizes up to 4096 (5 MP sensors
** such as 2592x1944 are common on these boards).  isi_try_fmt clamps the
** request to 2048 *before* asking the sensor, then copies whatever size the
** sensor picked back into the format without clamping again, so a sensor
** that snaps 2048x2048 to its 2592x1944 mode yields a format the ISI cannot
** capture (CFG2 has 11-bit size fields).  The limit assert has its own
** line. */
#include "isi_harness.h"

static u32 g_max_dim;

static void test_try_fmt (hegel_testcase *tc)
{
  h_reset (tc);
  h_draw_sensor (tc, false, g_max_dim);
  int cret;
  struct atmel_isi *isi = h_probe (&cret);
  HEGEL_ASSERT (cret == 0, "notify_complete failed: %d", cret);

  static const u32 fourccs[] = { V4L2_PIX_FMT_YUYV, V4L2_PIX_FMT_RGB565, V4L2_PIX_FMT_GREY,
                                 V4L2_PIX_FMT_Y16, V4L2_PIX_FMT_RGB32, V4L2_PIX_FMT_NV12 };
  struct v4l2_format f;
  memset (&f, 0, sizeof f);
  f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  u32 req_fourcc = fourccs[hegel_draw_int (tc, 0, ARRAY_SIZE (fourccs) - 1)];
  f.fmt.pix.pixelformat = req_fourcc;
  f.fmt.pix.width = (u32) hegel_draw_int (tc, 0, 5000);
  f.fmt.pix.height = (u32) hegel_draw_int (tc, 0, 5000);
  f.fmt.pix.field = (u32) hegel_draw_int (tc, 0, 9);

  char note[160];
  snprintf (note, sizeof note, "sensor %s %ux%u..%ux%u nmodes=%d; request %.4s %ux%u",
            h_snap_modes ? "modes" : "range", h_min_w, h_min_h, h_max_w, h_max_h, h_nmodes,
            (char *) &req_fourcc, f.fmt.pix.width, f.fmt.pix.height);
  hegel_note (tc, note);

  struct file file = { isi };
  int ret = isi_try_fmt_vid_cap (&file, NULL, &f);
  HEGEL_ASSERT (ret == 0, "TRY_FMT failed: %d", ret);

  struct v4l2_pix_format *p = &f.fmt.pix;
  const struct isi_format *fmt = find_format_by_fourcc (isi, p->pixelformat);
  HEGEL_ASSERT (fmt != NULL, "returned pixelformat 0x%x not enumerated", p->pixelformat);
  if (find_format_by_fourcc (isi, req_fourcc))
    HEGEL_ASSERT (p->pixelformat == req_fourcc, "supported format 0x%x replaced by 0x%x",
                  req_fourcc, p->pixelformat);
  HEGEL_ASSERT (p->width >= 1 && p->height >= 1, "empty image %ux%u", p->width, p->height);
  HEGEL_ASSERT (p->width <= MAX_SUPPORT_WIDTH && p->height <= MAX_SUPPORT_HEIGHT,
                "format %ux%u exceeds the ISI limit %ux%u", p->width, p->height,
                MAX_SUPPORT_WIDTH, MAX_SUPPORT_HEIGHT);
  HEGEL_ASSERT (p->field == V4L2_FIELD_NONE, "field %u", p->field);
  HEGEL_ASSERT ((u64) p->bytesperline == (u64) p->width * fmt->bpp,
                "bytesperline %u for width %u bpp %u", p->bytesperline, p->width, fmt->bpp);
  HEGEL_ASSERT ((u64) p->sizeimage == (u64) p->bytesperline * p->height,
                "sizeimage %u != %u * %u", p->sizeimage, p->bytesperline, p->height);
}

int main (void)
{
  int fail = 0;
  g_max_dim = 2048;   /* sensor within ISI limits */
  fail |= hegel_run_test_result_n (test_try_fmt, 1000);
  g_max_dim = 4096;   /* sensor larger than ISI */
  fail |= hegel_run_test_result_n (test_try_fmt, 1000);
  return fail;
}
