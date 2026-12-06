/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness test: the driver's dequeue pattern over an arbitrary response
** ring stays in bounds and keeps the ring positions consistent.
**
** The get ring holds arbitrary bytes and the firmware's read/write positions
** are anything in [0, RING] (values above RING are saa7164_bus_verify's
** deliberate BUG and are not drawn).  Then, as saa7164_cmd_dequeue does:
** peek a header into a zeroed tRsp; if that succeeds, bus_get(&tRsp, tmp, 0)
** with the driver's 512-byte tmp buffer.  Properties:
**   - no access outside the ring or tmp (ASan);
**   - a peek never moves the read position;
**   - a successful get advances the read position by exactly HDR + size and
**     never past the write position (it consumes only what was written);
**   - a get refused for size (> m_wMaxReqSize) or missing data leaves the
**     read position alone. */
#include "bus_harness.h"

static void body (hegel_testcase * tc)
{
  bh_make (0);
  struct saa7164_dev * dev = bh_dev;

  hegel_draw_bytes (tc, RING, RING, bh_getring, RING);
  u32 grp = (u32) hegel_draw_int (tc, 0, RING);
  u32 gwp = (u32) hegel_draw_int (tc, 0, RING);
  bh_set_reg (REG_GRP, grp);
  bh_set_reg (REG_GWP, gwp);

  char note[160];
  snprintf (note, sizeof note, "grp=%u gwp=%u", grp, gwp);
  hegel_note (tc, note);

  struct tmComResInfo tRsp;
  memset (&tRsp, 0, sizeof tRsp);
  int ret = saa7164_bus_get (dev, &tRsp, NULL, 1);
  HEGEL_ASSERT (bh_reg (REG_GRP) == grp, "peek moved the read position");
  if (ret != SAA_OK)
    return;
  /* bytes written, as the driver counts them (gwp == RING, grp == 0 is a full ring) */
  u32 avail = gwp >= grp ? gwp - grp : gwp + RING - grp;
  snprintf (note, sizeof note, "peeked size=%u seqno=%u avail=%u", tRsp.size, tRsp.seqno, avail);
  hegel_note (tc, note);

  u8 * tmp = malloc (512);
  ret = saa7164_bus_get (dev, &tRsp, tmp, 0);
  u32 now = bh_reg (REG_GRP);
  if (ret == SAA_OK) {
    HEGEL_ASSERT (now <= RING, "read position %u out of range", now);
    HEGEL_ASSERT (bh_used (grp, now) == (HDR + tRsp.size) % RING,
                  "read advanced by %u for a %u-byte message", bh_used (grp, now),
                  HDR + tRsp.size);
    HEGEL_ASSERT (HDR + tRsp.size <= avail, "consumed %u bytes but only %u were written",
                  HDR + tRsp.size, avail);
  } else {
    HEGEL_ASSERT (now == grp, "refused get (0x%x) moved the read position", ret);
  }
  free (tmp);
  bh_free ();
}

int main (void)
{
  hegel_run_test_n (body, 1000);
  return 0;
}
