/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Error path: shared reset lines in drivers/reset/core.c when the
** controller's .deassert fails (1 call in 3, -EIO).
**
** reset_control_deassert on a shared line increments deassert_count
** before calling .deassert and does not decrement it when .deassert
** fails (compare reset_control_reset, which does atomic_dec of
** triggered_count on failure).  The caller got an error and will not
** assert, so the count stays one too high: the next consumer's deassert
** sees a count != 1, skips the hardware and returns 0 with the line still
** asserted (P1), and the line is never asserted again when every
** consumer is done (P2).  reset_control_array_deassert's rollback
** (while (i--) assert) does not cover the failing element either.
** Expected red.  See shared_sm.h. */

#define SHARED_SM_FAILS 1
#include "shared_sm.h"

int main (void)
{
  sh_run (500);
  return 0;
}
