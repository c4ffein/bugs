/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* isi_formats_init + the format-enumeration ioctls
** (drivers/media/platform/atmel/atmel-isi.c), against a model built from
** the driver's isi_formats[] table and a drawn sensor code list (with
** repeats and codes the ISI cannot take).
**
** Properties:
**  - notify_complete fails with -ENXIO iff no enumerated code appears in
**    isi_formats[]; otherwise succeeds;
**  - user_formats has no repeated fourcc; each entry's mbus code was
**    enumerated by the sensor; every fourcc reachable from some enumerated
**    code is present; entries appear in first-discovery order (sensor
**    code order, then table order); current_fmt == user_formats[0];
**  - VIDIOC_ENUM_FMT returns user_formats[i] for i < n, -EINVAL beyond;
**  - VIDIOC_ENUM_FRAMESIZES rejects an unknown fourcc with -EINVAL;
**  - the default format (VGA, user_formats[0]) is in place;
**  - VIDIOC_ENUM_INPUT / S_INPUT accept only input 0. */
#include "isi_harness.h"

static void test_formats (hegel_testcase *tc)
{
  h_reset (tc);
  h_draw_sensor (tc, true, 2048);
  char note[128];
  int len = snprintf (note, sizeof note, "codes:");
  for (int i = 0; i < h_ncodes && len < 120; i++)
    len += snprintf (note + len, sizeof note - len, " %x", h_codes[i]);
  hegel_note (tc, note);

  int cret;
  struct atmel_isi *isi = h_probe (&cret);

  /* model */
  const struct isi_format *exp[ARRAY_SIZE (isi_formats)];
  unsigned int nexp = 0;
  for (int c = 0; c < h_ncodes; c++)
    for (size_t i = 0; i < ARRAY_SIZE (isi_formats); i++) {
      if (isi_formats[i].mbus_code != h_codes[c])
        continue;
      bool seen = false;
      for (unsigned int j = 0; j < nexp; j++)
        seen |= exp[j]->fourcc == isi_formats[i].fourcc;
      if (!seen)
        exp[nexp++] = &isi_formats[i];
    }

  if (nexp == 0) {
    HEGEL_ASSERT (cret == -ENXIO, "no usable code but notify_complete returned %d", cret);
    return;
  }
  HEGEL_ASSERT (cret == 0, "notify_complete failed: %d", cret);
  HEGEL_ASSERT (isi->num_user_formats == nexp, "%u user formats, expected %u",
                isi->num_user_formats, nexp);
  for (unsigned int i = 0; i < nexp; i++) {
    HEGEL_ASSERT (isi->user_formats[i] == exp[i], "user_formats[%u] is table entry %td, "
                  "expected %td", i, isi->user_formats[i] - isi_formats, exp[i] - isi_formats);
    for (unsigned int j = 0; j < i; j++)
      HEGEL_ASSERT (isi->user_formats[j]->fourcc != isi->user_formats[i]->fourcc,
                    "fourcc repeated at %u and %u", j, i);
  }
  HEGEL_ASSERT (isi->current_fmt == isi->user_formats[0], "current_fmt not user_formats[0]");
  HEGEL_ASSERT (isi->fmt.fmt.pix.pixelformat == isi->user_formats[0]->fourcc,
                "default format 0x%x", isi->fmt.fmt.pix.pixelformat);

  struct file file = { isi };
  unsigned int idx = (unsigned int) hegel_draw_int (tc, 0, (int) nexp + 3);
  struct v4l2_fmtdesc d;
  memset (&d, 0, sizeof d);
  d.index = idx;
  int r = isi_enum_fmt_vid_cap (&file, NULL, &d);
  if (idx < nexp)
    HEGEL_ASSERT (r == 0 && d.pixelformat == exp[idx]->fourcc, "ENUM_FMT %u: %d 0x%x", idx, r,
                  d.pixelformat);
  else
    HEGEL_ASSERT (r == -EINVAL, "ENUM_FMT %u past the end returned %d", idx, r);

  struct v4l2_frmsizeenum fs;
  memset (&fs, 0, sizeof fs);
  fs.pixel_format = V4L2_PIX_FMT_NV12;   /* never in isi_formats[] */
  HEGEL_ASSERT (isi_enum_framesizes (&file, NULL, &fs) == -EINVAL, "unknown fourcc accepted");

  unsigned int in = (unsigned int) hegel_draw_int (tc, 0, 3);
  struct v4l2_input vin;
  memset (&vin, 0, sizeof vin);
  vin.index = in;
  HEGEL_ASSERT ((isi_enum_input (&file, NULL, &vin) == 0) == (in == 0), "ENUM_INPUT %u", in);
  HEGEL_ASSERT ((isi_s_input (&file, NULL, in) == 0) == (in == 0), "S_INPUT %u", in);
}

int main (void)
{
  hegel_run_test_n (test_formats, 1000);
  return 0;
}
