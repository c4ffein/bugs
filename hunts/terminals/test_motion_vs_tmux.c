/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* mosh's emulator against tmux, token family "motion" (term_gen.h lists
** its kinds; term_check.h is the property). */

#define TERM_ORACLE "tmux"
#include "term_check.h"

static void test_motion_vs_tmux (hegel_testcase * tc) {
  term_check (tc, &term_family_motion);
}

int main (void) {
  return term_main (test_motion_vs_tmux, 400);
}
