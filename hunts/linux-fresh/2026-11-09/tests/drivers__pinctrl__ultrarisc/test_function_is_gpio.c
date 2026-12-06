/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ur_function_is_gpio (the .function_is_gpio pinmux op, which strict
** pinmux uses to let a GPIO request share a pin muxed as GPIO) over
** generated functions with 0..5 groups: a group may be a real group whose
** pins carry any function name, a group with no pins, or a name no group
** has.  Reference: true iff every group name resolves to a group with at
** least one pin whose (first-pin) function is "gpio"; a selector with no
** function is false.  Zero groups: the loop is vacuous and the op says
** true; the reference follows the code there (noted in the wiki, not
** asserted as a bug).  Also checks the op never dereferences past the
** group's pin/function arrays (ASan). */
#include "ur_harness.h"

static void test_function_is_gpio (hegel_testcase *tc)
{
  ur_setup (tc, false);
  struct pinctrl_dev *p = ur_pctldev;
  int ng = hegel_draw_int (tc, 0, 5);
  const char **gnames = calloc ((size_t) (ng ? ng : 1), sizeof *gnames);
  bool want = true;
  char msg[128];
  for (int i = 0; i < ng; i++) {
    int kind = hegel_draw_int (tc, 0, 3);
    if (kind == 3) {
      gnames[i] = "no-such-group";
      want = false;
      hegel_note (tc, "group: unresolvable name");
      continue;
    }
    unsigned int np = kind == 2 ? 0u : (unsigned int) hegel_draw_int (tc, 1, 4);
    unsigned int pins[4];
    for (unsigned int j = 0; j < np; j++)
      pins[j] = (unsigned int) hegel_draw_int (tc, 0, UR_NPINS - 1);
    const char *fn = hegel_draw_int (tc, 0, 1) ? "gpio"
                     : ur_func_names[hegel_draw_int (tc, 0, UR_NFUNC_NAMES - 1)];
    unsigned int sel = ur_add_group (pins, np, fn);
    gnames[i] = pinctrl_generic_get_group_name (p, sel);
    if (np == 0 || strcmp (fn, "gpio"))
      want = false;
    snprintf (msg, sizeof msg, "group %s: %u pins, function \"%s\"", gnames[i], np, fn);
    hegel_note (tc, msg);
  }
  struct pinfunction *pf = calloc (1, sizeof *pf);
  struct function_desc *fd = calloc (1, sizeof *fd);
  pf->name = "fn-under-test";
  pf->groups = gnames;
  pf->ngroups = (size_t) ng;
  fd->func = pf;
  unsigned int fsel = p->num_functions;
  radix_tree_insert (&p->pin_function_tree, fsel, fd);
  p->num_functions++;

  bool got = ur_pinmux_ops.function_is_gpio (p, fsel);
  HEGEL_ASSERT (got == want, "function_is_gpio(%d groups) = %d, reference %d", ng, got, want);
  HEGEL_ASSERT (!ur_pinmux_ops.function_is_gpio (p, fsel + 1 + (unsigned) hegel_draw_int (tc, 0, 50)),
                "a selector with no function is GPIO");
}

int main (void)
{
  hegel_run_test_n (test_function_is_gpio, 500);
  return 0;
}
