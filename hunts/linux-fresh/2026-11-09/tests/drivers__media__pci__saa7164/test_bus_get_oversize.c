/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness / contract test: saa7164_bus_get never writes more than the
** caller's msg->size bytes into the caller's buffer.
**
** The caller (saa7164_cmd_send) peeks a response, checks its size against the
** room left in its buffer, then calls bus_get with that header and
** buf + data_recd.  The ring is read again by that second call, so the size
** used for the copy is whatever the ring holds at that moment.  Here the
** firmware's header carries size S_dev while the caller asks for
** S_caller < S_dev (all other fields equal) and passes a buffer of exactly
** S_caller bytes.  Property: bus_get either rejects the message or copies at
** most S_caller bytes (ASan reports any write past the buffer), and on
** SAA_OK msg->size <= S_caller.
**
** Suspect (from reading): buf_size = msg->size is taken after msg was
** overwritten with the ring's header, and the expected-vs-actual check is
** dead (see test_bus_get_mismatch.c), so S_dev bytes are copied into the
** S_caller-byte buffer.  Expected red (heap-buffer-overflow write). */
#include "bus_harness.h"

static void body (hegel_testcase * tc)
{
  bh_make (0);
  struct saa7164_dev * dev = bh_dev;

  u32 start = (u32) hegel_draw_int (tc, 0, RING);
  bh_set_reg (REG_GWP, start);
  bh_set_reg (REG_GRP, start);

  u16 s_dev = (u16) hegel_draw_int (tc, 1, MAXREQ);
  u16 s_caller = (u16) hegel_draw_int (tc, 0, s_dev - 1);
  struct tmComResInfo sent;
  bh_draw_msg (tc, &sent, s_dev);
  u8 payload[MAXREQ];
  hegel_draw_bytes (tc, s_dev, s_dev, payload, sizeof payload);
  bh_fw_respond (&sent, payload, s_dev);

  char note[160];
  snprintf (note, sizeof note, "start=%u s_dev=%u s_caller=%u", start, s_dev, s_caller);
  hegel_note (tc, note);

  struct tmComResInfo m = sent;
  m.size = s_caller;
  u8 * buf = malloc (s_caller ? s_caller : 1);
  int ret = saa7164_bus_get (dev, &m, buf, 0);
  if (ret == SAA_OK)
    HEGEL_ASSERT (m.size <= s_caller, "bus_get returned size %u for a %u-byte request",
                  m.size, s_caller);
  free (buf);
  bh_free ();
}

int main (void)
{
  hegel_run_test_n (body, 500);
  return 0;
}
