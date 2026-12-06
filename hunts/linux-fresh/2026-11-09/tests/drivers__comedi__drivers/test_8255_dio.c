/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The comedi_8255 subdevice's insn_bits and insn_config
** (drivers/comedi/drivers/comedi_8255.c) against an 8255 model, over a
** drawn sequence of instructions on drawn channels (0..23).
**
** Properties (model):
**  - insn_config INPUT / OUTPUT on channel c switches c's whole group (A =
**    0..7, B = 8..15, C low = 16..19, C high = 20..23) and the chip's
**    control word then encodes exactly s->io_bits (1 = output); QUERY
**    answers the group's direction without touching the chip; any other
**    config id is -EINVAL, chip untouched;
**  - insn_bits with mask data[0] / bits data[1]: s->state takes the masked
**    bits (mask limited to 24 channels); exactly the ports whose byte of
**    the mask is non-zero are written, each with its byte of s->state; the
**    return is insn->n and data[1] is the 24-bit value the chip presents
**    (output latches on outputs, the pins on inputs);
**  - every bus access is a byte access to one of the 4 registers.
** (This model keeps output latches across a mode set; the datasheet's
** latch reset is test_8255_modeset.c.) */
#include "t8255_common.h"

static void test_8255_dio (hegel_testcase * tc)
{
  char buf[200];
  struct t8255 t;
  int r = t8255_draw (tc, &t, 0);
  HEGEL_ASSERT (r == 0, "init returned %d", r);

  hegel_collection c = hegel_collection_new (tc, 0, 30);
  while (hegel_collection_more (tc, c)) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int op = hegel_draw_int (tc, 0, 1);
    struct comedi_insn insn;
    unsigned data[2];
    memset (&insn, 0, sizeof insn);
    insn.n = 2;
    unsigned w0[3] = { P.ndata_writes[0], P.ndata_writes[1], P.ndata_writes[2] };
    unsigned nctrl0 = P.nctrl;

    if (op == 0) {
      unsigned chan = (unsigned) hegel_draw_int (tc, 0, 23);
      static const unsigned ids[] = { INSN_CONFIG_DIO_INPUT, INSN_CONFIG_DIO_OUTPUT,
                                      INSN_CONFIG_DIO_QUERY, INSN_CONFIG_RESET };
      unsigned id = ids[hegel_draw_int (tc, 0, 3)];
      hegel_stop_span (tc, 0);
      insn.chanspec = chan;
      data[0] = id;
      data[1] = 0xdead;
      unsigned gmask = chan < 8 ? 0xff : chan < 16 ? 0xff00 : chan < 20 ? 0x0f0000 : 0xf00000;
      unsigned io0 = t.s.io_bits;
      snprintf (buf, sizeof buf, "config chan %u id %u (io_bits 0x%06x)", chan, id, io0);
      hegel_note (tc, buf);
      r = t.s.insn_config (&t.dev, &t.s, &insn, data);
      if (id == INSN_CONFIG_DIO_INPUT || id == INSN_CONFIG_DIO_OUTPUT) {
        unsigned want = id == INSN_CONFIG_DIO_OUTPUT ? (io0 | gmask) : (io0 & ~gmask);
        HEGEL_ASSERT (r == (int) insn.n, "%s: returned %d", buf, r);
        HEGEL_ASSERT (t.s.io_bits == want, "%s: io_bits 0x%06x, expected 0x%06x", buf,
                      t.s.io_bits, want);
        HEGEL_ASSERT (P.nctrl == nctrl0 + 1, "%s: %u control words", buf, P.nctrl - nctrl0);
        HEGEL_ASSERT (m8255_io_bits () == t.s.io_bits, "%s: chip directions 0x%06x, io_bits "
                      "0x%06x (control 0x%02x)", buf, m8255_io_bits (), t.s.io_bits, P.ctrl);
        HEGEL_ASSERT ((P.ctrl & 0xe4) == 0x80, "%s: control 0x%02x is not mode 0", buf, P.ctrl);
      } else if (id == INSN_CONFIG_DIO_QUERY) {
        unsigned want = (io0 & gmask) ? COMEDI_OUTPUT : COMEDI_INPUT;
        HEGEL_ASSERT (r == (int) insn.n && data[1] == want, "%s: returned %d, data[1] %u", buf,
                      r, data[1]);
        HEGEL_ASSERT (P.nctrl == nctrl0 && t.s.io_bits == io0, "%s: query changed something",
                      buf);
      } else {
        HEGEL_ASSERT (r == -EINVAL, "%s: returned %d", buf, r);
        HEGEL_ASSERT (P.nctrl == nctrl0 && t.s.io_bits == io0, "%s: changed something", buf);
      }
    } else {
      unsigned mask = (unsigned) hegel_draw_i64 (tc, 0, 0xffffffffLL);
      if (hegel_draw_int (tc, 0, 1))
        mask &= 0xff << (8 * hegel_draw_int (tc, 0, 2));
      unsigned bits = (unsigned) hegel_draw_i64 (tc, 0, 0xffffffffLL);
      hegel_stop_span (tc, 0);
      unsigned st0 = t.s.state;
      data[0] = mask;
      data[1] = bits;
      snprintf (buf, sizeof buf, "bits mask 0x%08x bits 0x%08x (state 0x%06x)", mask, bits, st0);
      hegel_note (tc, buf);
      r = t.s.insn_bits (&t.dev, &t.s, &insn, data);
      unsigned m = mask & 0xffffff;
      unsigned want_state = (st0 & ~m) | (bits & m);
      int i;
      HEGEL_ASSERT (r == (int) insn.n, "%s: returned %d", buf, r);
      HEGEL_ASSERT (t.s.state == want_state, "%s: state 0x%06x, expected 0x%06x", buf,
                    t.s.state, want_state);
      for (i = 0; i < 3; i++) {
        unsigned bytemask = (m >> (8 * i)) & 0xff;
        unsigned nw = P.ndata_writes[i] - w0[i];
        HEGEL_ASSERT (nw == (bytemask ? 1u : 0u), "%s: port %c written %u times", buf, 'A' + i,
                      nw);
        if (bytemask)
          HEGEL_ASSERT (P.latch[i] == ((t.s.state >> (8 * i)) & 0xff),
                        "%s: port %c latch 0x%02x, state byte 0x%02x", buf, 'A' + i,
                        P.latch[i], (t.s.state >> (8 * i)) & 0xff);
      }
      HEGEL_ASSERT (data[1] == m8255_value (), "%s: data[1] 0x%06x, chip shows 0x%06x", buf,
                    data[1], m8255_value ());
    }
    HEGEL_ASSERT (!P.bad, "%s", P.bad_msg);
  }
  hegel_collection_free (tc, c);
  free (t.s.private);
}

int main (void)
{
  hegel_run_test_n (test_8255_dio, 1000);
  return 0;
}
