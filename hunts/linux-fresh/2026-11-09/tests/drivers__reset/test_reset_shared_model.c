/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model test: shared reset lines in drivers/reset/core.c
** (reset_control_deassert / _assert / _status on shared handles and
** shared arrays) with a controller whose ops never fail.  See shared_sm.h
** for the properties (P1-P4); expected green. */

#define SHARED_SM_FAILS 0
#include "shared_sm.h"

int main (void)
{
  sh_run (500);
  return 0;
}
