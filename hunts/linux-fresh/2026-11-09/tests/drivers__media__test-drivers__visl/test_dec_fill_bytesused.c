/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_fill_bytesused (visl-dec.c) formats one "bytesused[i]: ... length[i]:
** ... data_offset[i]: ..." group per plane into buf and returns a length the
** caller (visl_tpg_fill's OUTPUT queue status) adds to its write offset.
**
** Contract, as for the scnprintf it wraps: the return value is the number
** of characters now in buf (== strlen(buf)) and is < bufsz, and buf holds
** the group of every plane, in order.
**
** Suspect (from reading): each iteration writes at buf (not buf + len) yet
** the lengths are summed, so with two or more planes buf holds only the
** last plane and the returned length exceeds strlen(buf), possibly bufsz;
** the caller then indexes &buf[len] past what was written and, once len >
** TPG_STR_BUF_SZ, computes TPG_STR_BUF_SZ - len as a huge size_t.  Latent
** through the driver as it stands: visl's queue_setup gives OUTPUT buffers
** exactly one plane.  Expected red with num_planes >= 2. */
#include "visl_dec_harness.h"

static void test_fill_bytesused (hegel_testcase * tc)
{
  struct vb2_v4l2_buffer * vb;
  unsigned i, np;
  size_t bufsz;
  char * buf;
  int ret;
  char note[96];

  vh_reset_shim ();
  np = hegel_draw_int (tc, 1, VB2_MAX_PLANES);
  bufsz = hegel_draw_int (tc, 1, 1024);
  vb = vh_buffer_new (tc, NULL, 0, np);
  for (i = 0; i < np; i++) {
    vb->planes[i].bytesused = hegel_draw_int (tc, 0, INT_MAX);
    vb->planes[i].length = hegel_draw_int (tc, 0, INT_MAX);
    vb->planes[i].data_offset = hegel_draw_int (tc, 0, INT_MAX);
  }
  snprintf (note, sizeof note, "num_planes=%u bufsz=%zu", np, bufsz);
  hegel_note (tc, note);

  buf = malloc (bufsz);                 /* exact size: ASan sees overruns */
  memset (buf, 'X', bufsz);
  ret = visl_fill_bytesused (vb, buf, bufsz);

  HEGEL_ASSERT (ret >= 0 && (size_t) ret < bufsz, "returned %d for bufsz %zu", ret, bufsz);
  HEGEL_ASSERT ((size_t) ret == strnlen (buf, bufsz),
                "returned %d but buf holds %zu characters (num_planes %u)",
                ret, strnlen (buf, bufsz), np);
  if (bufsz > (size_t) np * 80) {
    /* Room for every group: each plane's group is present, in order. */
    const char * at = buf;
    for (i = 0; i < np; i++) {
      char key[32];
      snprintf (key, sizeof key, "bytesused[%u]: %u ", i, vb->planes[i].bytesused);
      at = strstr (at, key);
      HEGEL_ASSERT (at != NULL, "plane %u missing from '%s'", i, buf);
    }
  }
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_fill_bytesused, 1000);
  return 0;
}
