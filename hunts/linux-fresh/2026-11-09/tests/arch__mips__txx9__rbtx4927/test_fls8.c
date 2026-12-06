/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* __fls8 (arch/mips/include/asm/txx9/generic.h), the "find last set" the
** rbtx4927 irq decoder is built on.
**
** Properties (differential + contract): for every x in 1..255,
**   __fls8 (x) == 31 - __builtin_clz (x), i.e. the index of the highest set
**   bit, and 1 << r <= x < 2 << r.  Header comment: "returns 0..7".
** x = 0 is outside the contract (callers check it first); the test only
** notes what it returns. */
#include "hegel_c.h"
#include <stdlib.h>
#include <string.h>
#include "arch/mips/txx9/rbtx4927/irq.c"
#include "rbtx_irq_stubs.h"

static void test_fls8 (hegel_testcase * tc)
{
  int x = hegel_draw_int (tc, 1, 255);
  unsigned r = __fls8 ((unsigned char) x);
  unsigned expect = 31u - (unsigned) __builtin_clz ((unsigned) x);
  HEGEL_ASSERT (r <= 7, "__fls8(0x%02x) = %u, outside 0..7", x, r);
  HEGEL_ASSERT (r == expect, "__fls8(0x%02x) = %u, expected %u", x, r, expect);
  HEGEL_ASSERT ((1u << r) <= (unsigned) x && (unsigned) x < (2u << r),
                "__fls8(0x%02x) = %u is not the top bit", x, r);
}

int main (void)
{
  hegel_run_test_n (test_fls8, 500);
  return 0;
}
