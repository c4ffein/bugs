/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* mosh's emulator against xterm, token family "invisible" (term_gen.h lists
** its kinds; term_check.h is the property). */

#define TERM_ORACLE "xterm"
#include "term_check.h"

static void test_invisible_vs_xterm (hegel_testcase * tc) {
  term_check (tc, &term_family_invisible);
}

int main (void) {
  return term_main (test_invisible_vs_xterm, 400);
}
