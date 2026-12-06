/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract from kernel-doc, drivers/comedi/drivers/ni_routes.{c,h}):
** a direct register value is accepted only if it IS a register value of
** the table.  Table register values are 7-bit (V(x) keeps x & 0x7f).
**   (a) ni_find_route_source(r, dest), r any u8: "If the source was not found
**       (i.e. the register value is not valid for any routes to the
**       destination), -EINVAL is returned" -- so r > 0x7f, which no table
**       holds, must give -EINVAL.  The lookup compares a cell with V(r),
**       and V() masks r to 7 bits, so 0x80 | x is taken for x.
**   (b) ni_get_reg_value_roffs(src, dest, t, off) for a direct value
**       (src < NI_NAMES_BASE), as ni_check_trigger_arg_roffs uses it on
**       CR_CHAN(cmd->*_arg) (0..0xffff, from user space): "Return: the
**       register value (>0) ... if the src is valid for the given
**       destination; -1 otherwise".  A result >= 0 must be src + off itself,
**       a 7-bit value the table holds for dest.  The code converts src + off
**       to u8 for the validity check but returns it as s8, so e.g. 0x105 is
**       validated as 0x05 and returned as 5, and ni_check_trigger_arg
**       accepts it.
** Expected red if the aliasing is real; each half has its own origin. */
#include "niroutes_tu.h"

static int row_holds (const u8 *rv, int dest, int value)
{
  int s;
  if (value < 0 || value > 0x7f)
    return 0;
  for (s = NIR_BASE; s <= NIR_LAST; ++s)
    if (nir_rv (rv, s, dest) == (0x80u | (unsigned) value))
      return 1;
  return 0;
}

/* a destination whose row has at least one set cell, else any name */
static int draw_dest (hegel_testcase *tc, const u8 *rv)
{
  int tries;
  for (tries = 0; tries < 4; ++tries) {
    int d = hegel_draw_int (tc, NIR_BASE, NIR_LAST);
    int s;
    for (s = NIR_BASE; s <= NIR_LAST; ++s)
      if (nir_rv (rv, s, d))
        return d;
  }
  return hegel_draw_int (tc, NIR_BASE, NIR_LAST);
}

static void test_alias (hegel_testcase *tc)
{
  struct ni_route_tables t = nir_draw_tables (tc, NULL, NULL);
  int dest = draw_dest (tc, t.route_values);
  int raw = hegel_draw_int (tc, 0, 255);
  int off = hegel_draw_int (tc, 0, 1); /* ni_mio_common passes 0 or 1 */
  int src = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, 0xffff) /* CR_CHAN range */
                                 : (hegel_draw_int (tc, 0, 3) << 7) | hegel_draw_int (tc, 0, 0x7f);
  int s, got;
  char buf[96];

  snprintf (buf, sizeof buf, "dest %d, raw 0x%x, src 0x%x, off %d", dest, raw, src, off);
  hegel_note (tc, buf);

  s = ni_find_route_source ((u8) raw, dest, &t);
  if (raw > 0x7f)
    HEGEL_ASSERT (s == -EINVAL,
                  "(a) ni_find_route_source(0x%x, %d) = %d: 0x%x is no table register value "
                  "(aliases 0x%x)", raw, dest, s, raw, raw & 0x7f);

  if (src >= NIR_BASE)
    return; /* a name, not a direct register value */
  got = ni_get_reg_value_roffs (src, dest, &t, off);
  if (got >= 0) {
    HEGEL_ASSERT (got == src + off && row_holds (t.route_values, dest, src + off),
                  "(b) ni_get_reg_value_roffs(0x%x, %d, off %d) = %d: 0x%x is no register "
                  "value of the table for this dest", src, dest, off, got, src + off);
  } else {
    HEGEL_ASSERT (!row_holds (t.route_values, dest, src + off),
                  "ni_get_reg_value_roffs(0x%x, %d, off %d) = %d rejects a table value", src,
                  dest, off, got);
  }
  HEGEL_ASSERT ((ni_check_trigger_arg_roffs (src, dest, &t, off) == 0) == (got >= 0),
                "ni_check_trigger_arg_roffs disagrees with ni_get_reg_value_roffs = %d", got);
}

int main (void)
{
  nir_setup ();
  hegel_run_test_n (test_alias, 1000);
  return 0;
}
