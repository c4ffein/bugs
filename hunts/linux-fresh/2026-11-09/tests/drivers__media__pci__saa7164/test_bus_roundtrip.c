/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model test: saa7164_bus_set / saa7164_bus_get over one ring in loopback
** behave as a FIFO of (header, payload) messages.
**
** From a random empty starting position in [0, RING], a random sequence of
** sets and gets runs against a plain queue model:
**   - set succeeds iff HDR + size < free space (the driver needs strictly
**     more room than the message, so the ring never fills completely), and
**     returns SAA_ERR_NO_RESOURCES otherwise; the caller's msg is restored
**     to CPU order afterwards;
**   - a peek returns the oldest message's header and leaves the ring alone;
**   - a get returns exactly the oldest message's payload and header;
**   - an empty ring peeks as SAA_ERR_EMPTY;
**   - positions stay in [0, RING] (saa7164_bus_verify would BUG otherwise). */
#include "bus_harness.h"

#define MAXQ 64

struct qmsg {
  struct tmComResInfo h;
  u8 payload[MAXREQ];
};

static void body (hegel_testcase * tc)
{
  struct saa7164_dev * dev = bh_make (1);
  static struct qmsg q[MAXQ];
  int head = 0, count = 0;

  u32 start = (u32) hegel_draw_int (tc, 0, RING);
  bh_set_reg (REG_SWP, start);
  bh_set_reg (REG_SRP, start);

  int nops = hegel_draw_int (tc, 1, 80);
  char note[160];
  snprintf (note, sizeof note, "start=%u nops=%d", start, nops);
  hegel_note (tc, note);

  for (int op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 2);   /* 0 set, 1 get, 2 peek */
    u32 swp = bh_reg (REG_SWP), srp = bh_reg (REG_SRP);
    if (kind == 0) {
      u16 size = (u16) hegel_draw_int (tc, 0, MAXREQ);
      struct tmComResInfo m, orig;
      bh_draw_msg (tc, &m, size);
      orig = m;
      u8 * payload = malloc (size ? size : 1);
      hegel_draw_bytes (tc, size, size, payload, size ? size : 1);
      u32 used = bh_used (srp, swp);
      int expect_ok = (HDR + size < RING - used) && count < MAXQ;
      if (count >= MAXQ) { free (payload); continue; }
      snprintf (note, sizeof note, "op %d: set size=%u swp=%u srp=%u used=%u", op, size,
                swp, srp, used);
      hegel_note (tc, note);
      int ret = saa7164_bus_set (dev, &m, payload);
      HEGEL_ASSERT (ret == (expect_ok ? SAA_OK : SAA_ERR_NO_RESOURCES),
                    "set returned 0x%x, expected 0x%x (size %u, used %u)", ret,
                    expect_ok ? SAA_OK : SAA_ERR_NO_RESOURCES, size, used);
      HEGEL_ASSERT (bh_msg_eq (&m, &orig), "bus_set left the caller's msg modified");
      if (ret == SAA_OK) {
        struct qmsg * e = &q[(head + count) % MAXQ];
        e->h = orig;
        memcpy (e->payload, payload, size);
        count++;
        HEGEL_ASSERT (bh_used (bh_reg (REG_SRP), bh_reg (REG_SWP)) == used + HDR + size,
                      "write position advanced by %u, expected %u",
                      bh_used (srp, bh_reg (REG_SWP)), HDR + size);
      } else {
        HEGEL_ASSERT (bh_reg (REG_SWP) == swp, "failed set moved the write position");
      }
      free (payload);
    } else {
      struct tmComResInfo pk;
      memset (&pk, 0, sizeof pk);
      snprintf (note, sizeof note, "op %d: %s swp=%u srp=%u count=%d", op,
                kind == 1 ? "get" : "peek", swp, srp, count);
      hegel_note (tc, note);
      int ret = saa7164_bus_get (dev, &pk, NULL, 1);
      if (count == 0) {
        HEGEL_ASSERT (ret == SAA_ERR_EMPTY, "peek on empty ring returned 0x%x", ret);
        continue;
      }
      struct qmsg * e = &q[head];
      HEGEL_ASSERT (ret == SAA_OK, "peek returned 0x%x with %d queued", ret, count);
      HEGEL_ASSERT (bh_msg_eq (&pk, &e->h),
                    "peek header mismatch: size %u vs %u, seqno %u vs %u", pk.size,
                    e->h.size, pk.seqno, e->h.seqno);
      HEGEL_ASSERT (bh_reg (REG_SRP) == srp, "peek moved the read position");
      if (kind == 2)
        continue;
      struct tmComResInfo want = e->h;
      u8 * buf = malloc (want.size ? want.size : 1);
      ret = saa7164_bus_get (dev, &want, buf, 0);
      HEGEL_ASSERT (ret == SAA_OK, "get returned 0x%x", ret);
      HEGEL_ASSERT (bh_msg_eq (&want, &e->h), "get header mismatch");
      HEGEL_ASSERT (memcmp (buf, e->payload, e->h.size) == 0,
                    "get payload differs from what was set (size %u, srp %u)", e->h.size, srp);
      HEGEL_ASSERT (bh_used (srp, bh_reg (REG_SRP)) == HDR + e->h.size,
                    "read position advanced by %u, expected %u",
                    bh_used (srp, bh_reg (REG_SRP)), HDR + e->h.size);
      free (buf);
      head = (head + 1) % MAXQ;
      count--;
    }
    HEGEL_ASSERT (bh_reg (REG_SWP) <= RING && bh_reg (REG_SRP) <= RING,
                  "positions out of range: swp=%u srp=%u", bh_reg (REG_SWP), bh_reg (REG_SRP));
  }
  bh_free ();
}

int main (void)
{
  hegel_run_test_n (body, 1000);
  return 0;
}
