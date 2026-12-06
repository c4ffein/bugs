/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8255 (drivers/comedi/drivers/comedi_8255.c): s->state against the
** chip's output latches when a direction change rewrites the mode.
**
** The 8255 datasheet: writing a mode-set control word resets all output
** latches to 0.  subdev_8255_do_config writes a mode-set word on every
** INSN_CONFIG_DIO_INPUT/OUTPUT and does not rewrite the ports, so after a
** direction change the chip may drive 0 on outputs that s->state (what
** insn_bits reports as written) says are 1.
** Property (model with latch reset on mode set): after every instruction,
** each output bit the chip drives equals the same bit of s->state.
** Expected red if the latch reset holds for the parts comedi supports;
** green would mean the driver restores the outputs.  Either way it shows
** whether comedi's state and the pins can disagree. */
#include "t8255_common.h"

static void test_8255_modeset (hegel_testcase * tc)
{
  char buf[200];
  struct t8255 t;
  int r = t8255_draw (tc, &t, 1);
  HEGEL_ASSERT (r == 0, "init returned %d", r);

  hegel_collection c = hegel_collection_new (tc, 0, 20);
  while (hegel_collection_more (tc, c)) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    struct comedi_insn insn;
    unsigned data[2];
    memset (&insn, 0, sizeof insn);
    insn.n = 2;
    if (hegel_draw_int (tc, 0, 1)) {
      unsigned chan = (unsigned) hegel_draw_int (tc, 0, 23);
      unsigned id = hegel_draw_int (tc, 0, 1) ? INSN_CONFIG_DIO_OUTPUT : INSN_CONFIG_DIO_INPUT;
      hegel_stop_span (tc, 0);
      insn.chanspec = chan;
      data[0] = id;
      data[1] = 0;
      snprintf (buf, sizeof buf, "config chan %u %s", chan,
                id == INSN_CONFIG_DIO_OUTPUT ? "output" : "input");
      hegel_note (tc, buf);
      r = t.s.insn_config (&t.dev, &t.s, &insn, data);
    } else {
      data[0] = (unsigned) hegel_draw_int (tc, 0, 0xffffff);
      data[1] = (unsigned) hegel_draw_int (tc, 0, 0xffffff);
      hegel_stop_span (tc, 0);
      snprintf (buf, sizeof buf, "bits mask 0x%06x bits 0x%06x", data[0], data[1]);
      hegel_note (tc, buf);
      r = t.s.insn_bits (&t.dev, &t.s, &insn, data);
    }
    HEGEL_ASSERT (r == (int) insn.n, "%s: returned %d", buf, r);
    unsigned out = m8255_io_bits ();
    unsigned driven = (P.latch[0] | (P.latch[1] << 8) | (P.latch[2] << 16)) & out;
    HEGEL_ASSERT (driven == (t.s.state & out), "%s: chip drives 0x%06x on outputs 0x%06x, "
                  "s->state says 0x%06x", buf, driven, out, t.s.state & out);
  }
  hegel_collection_free (tc, c);
  free (t.s.private);
}

int main (void)
{
  hegel_run_test_n (test_8255_modeset, 500);
  return 0;
}
