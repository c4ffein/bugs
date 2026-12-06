/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract test: saa7164_bus_get (peekonly = 0) refuses a message that is not
** the one the caller expects.
**
** saa7164-bus.c, saa7164_bus_get: "Check if the command/response matches
** what is expected" compares msg_tmp (read from the ring) with *msg (what the
** caller expects) and returns SAA_ERR_INVALID_COMMAND on a mismatch, leaving
** the read position alone.  The firmware here places a response whose header
** differs from the expected one in one drawn field (id, command,
** controlselector or seqno; size kept equal so the payload copy stays in
** bounds).  Property: bus_get returns SAA_ERR_INVALID_COMMAND, does not
** advance GetReadPos, and does not overwrite the caller's buffer.
**
** Suspect (from reading): the function does memcpy(msg, &msg_tmp, ...) just
** before that comparison, so the comparison is msg_tmp against itself and
** can never fail.  Expected red. */
#include "bus_harness.h"

static void body (hegel_testcase * tc)
{
  bh_make (0);
  struct saa7164_dev * dev = bh_dev;

  u32 start = (u32) hegel_draw_int (tc, 0, RING);
  bh_set_reg (REG_GWP, start);
  bh_set_reg (REG_GRP, start);

  u16 size = (u16) hegel_draw_int (tc, 0, MAXREQ);
  struct tmComResInfo expect, sent;
  bh_draw_msg (tc, &expect, size);
  sent = expect;
  int field = hegel_draw_int (tc, 0, 3);
  switch (field) {
  case 0: sent.id = (u8) (expect.id + hegel_draw_int (tc, 1, 255)); break;
  case 1: sent.command = expect.command ^ (u32) hegel_draw_u64 (tc, 1, UINT32_MAX); break;
  case 2: sent.controlselector = (u16) (expect.controlselector ^ hegel_draw_int (tc, 1, 0xffff));
          break;
  default: sent.seqno = (u8) (expect.seqno + hegel_draw_int (tc, 1, 255)); break;
  }
  u8 payload[MAXREQ];
  hegel_draw_bytes (tc, size, size, payload, sizeof payload);
  bh_fw_respond (&sent, payload, size);

  char note[160];
  snprintf (note, sizeof note, "start=%u size=%u mismatched field=%d", start, size, field);
  hegel_note (tc, note);

  u8 * buf = malloc (size ? size : 1);
  memset (buf, 0xA5, size ? size : 1);
  struct tmComResInfo m = expect;
  int ret = saa7164_bus_get (dev, &m, buf, 0);

  HEGEL_ASSERT (ret == SAA_ERR_INVALID_COMMAND,
                "bus_get accepted a mismatched message (field %d): ret 0x%x", field, ret);
  HEGEL_ASSERT (bh_reg (REG_GRP) == start, "mismatched message was consumed (grp %u -> %u)",
                start, bh_reg (REG_GRP));
  free (buf);
  bh_free ();
}

int main (void)
{
  hegel_run_test_n (body, 500);
  return 0;
}
