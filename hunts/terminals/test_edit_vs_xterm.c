/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* mosh's emulator against xterm, token family "edit" (term_gen.h lists
** its kinds; term_check.h is the property). */

#define TERM_ORACLE "xterm"
#include "term_check.h"

static void test_edit_vs_xterm (hegel_testcase * tc) {
  term_check (tc, &term_family_edit);
}

int main (void) {
  return term_main (test_edit_vs_xterm, 400);
}
