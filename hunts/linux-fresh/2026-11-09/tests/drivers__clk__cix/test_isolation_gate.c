/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Isolation property for the Sky1 audss clocks: enable/disable of one gate must not change
** the observable state (is_enabled, get_parent, recalc_rate) of any other
** registered clock.  See sky1_check_isolation in sky1_harness.h. */
#include "sky1_harness.h"

static void test_isolation (hegel_testcase *tc)
{
  sky1_check_isolation (tc, SKY1_GATE);
}

int main (void)
{
  hegel_run_test_n (test_isolation, 1000);
  return 0;
}
