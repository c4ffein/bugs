/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_update_divisors + comedi_8254_pacer_enable
** (drivers/comedi/drivers/comedi_8254.c) on the 8254 bus model.
**
** Properties (model), for drawn counters c1, c2 (0..3), drawn next
** divisors (0..65536) and enable on/off:
**  - c1 or c2 > 2, or c1 == c2: nothing reaches the bus;
**  - otherwise both counters get one control word: mode 2 (rate generator)
**    binary when enabling, mode 0 binary when disabling, LSB-then-MSB;
**  - when enabling, the counters are loaded with divisor2 then divisor1
**    (second counter first, as the comment requires), each count being the
**    divisor masked to 16 bits (65536 -> 0, which the 8254 counts as
**    65536); disabling writes no count;
**  - the third counter is never touched;
**  - every access lands on a chip register (model check). */
#include "t8254_common.h"

static void test_8254_pacer (hegel_testcase * tc)
{
  char buf[200];
  struct t8254_chip ch;
  t8254_draw_chip (tc, &ch, 0);

  unsigned c1 = (unsigned) hegel_draw_int (tc, 0, 3);
  unsigned c2 = (unsigned) hegel_draw_int (tc, 0, 3);
  int enable = hegel_draw_int (tc, 0, 1);
  ch.t->next_div = (unsigned) hegel_draw_int (tc, 0, 65536);
  ch.t->next_div1 = (unsigned) hegel_draw_int (tc, 0, 65536);
  ch.t->next_div2 = (unsigned) hegel_draw_int (tc, 0, 65536);
  snprintf (buf, sizeof buf, "pacer c1 %u c2 %u %s next_div1 %u next_div2 %u", c1, c2,
            enable ? "enable" : "disable", ch.t->next_div1, ch.t->next_div2);
  hegel_note (tc, buf);

  comedi_8254_update_divisors (ch.t);
  HEGEL_ASSERT (ch.t->divisor1 == (ch.t->next_div1 & 0xffff)
                && ch.t->divisor2 == (ch.t->next_div2 & 0xffff)
                && ch.t->divisor == (ch.t->next_div & 0xffff), "update_divisors");

  unsigned nlog0 = M.nlog;
  unsigned long acc0 = shim_bus_accesses;
  unsigned modes0[3] = { M.c[0].nmodes, M.c[1].nmodes, M.c[2].nmodes };
  unsigned loads0[3] = { M.c[0].nloads, M.c[1].nloads, M.c[2].nloads };

  comedi_8254_pacer_enable (ch.t, c1, c2, enable);
  HEGEL_ASSERT (!M.bad, "%s", M.bad_msg);

  if (c1 > 2 || c2 > 2 || c1 == c2) {
    HEGEL_ASSERT (shim_bus_accesses == acc0, "invalid counters but %lu bus accesses",
                  shim_bus_accesses - acc0);
    kfree (ch.t);
    return;
  }
  unsigned other = 3 - c1 - c2;
  unsigned want_mode = 0x30 | (enable ? I8254_MODE2 : I8254_MODE0) | I8254_BINARY;
  HEGEL_ASSERT (M.c[c1].nmodes == modes0[c1] + 1 && M.c[c1].ctrl == want_mode,
                "counter %u control 0x%02x (want 0x%02x)", c1, M.c[c1].ctrl, want_mode);
  HEGEL_ASSERT (M.c[c2].nmodes == modes0[c2] + 1 && M.c[c2].ctrl == want_mode,
                "counter %u control 0x%02x (want 0x%02x)", c2, M.c[c2].ctrl, want_mode);
  HEGEL_ASSERT (M.c[other].nmodes == modes0[other] && M.c[other].nloads == loads0[other],
                "counter %u (not in the pacer) was touched", other);
  if (!enable) {
    HEGEL_ASSERT (M.c[c1].nloads == loads0[c1] && M.c[c2].nloads == loads0[c2],
                  "disable wrote a count");
  } else {
    HEGEL_ASSERT (M.c[c1].nloads == loads0[c1] + 1 && M.c[c1].ce == ch.t->divisor1,
                  "counter %u count 0x%x, divisor1 0x%x", c1, M.c[c1].ce, ch.t->divisor1);
    HEGEL_ASSERT (M.c[c2].nloads == loads0[c2] + 1 && M.c[c2].ce == ch.t->divisor2,
                  "counter %u count 0x%x, divisor2 0x%x", c2, M.c[c2].ce, ch.t->divisor2);
    /* order: the last count byte written to c2 precedes the first one to c1 */
    int last_c2 = -1, first_c1 = -1;
    unsigned i;
    for (i = nlog0; i < M.nlog && i < M8254_LOG; i++) {
      if (M.log_reg[i] == (int) c2) last_c2 = (int) i;
      if (M.log_reg[i] == (int) c1 && first_c1 < 0) first_c1 = (int) i;
    }
    HEGEL_ASSERT (last_c2 >= 0 && first_c1 >= 0 && last_c2 < first_c1,
                  "counter %u loaded before counter %u was complete", c1, c2);
  }
  kfree (ch.t);
}

int main (void)
{
  hegel_run_test_n (test_8254_pacer, 1000);
  return 0;
}
