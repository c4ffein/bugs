/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    drivers/acpi/acpica/pstree.c  acpi_ps_get_depth_next()
** Property:  the loop the callers write,
**                for (op = start; op; op = acpi_ps_get_depth_next (origin, op))
**            ends, and visits each op exactly once, parents before their
**            arguments and arguments in list order.  Three call patterns:
**            (A) start = the tree's root, origin = an op on the tree's
**                rightmost path (it and all its ancestors are last
**                arguments): every op of the tree;
**            (B) start = origin = the root: every op of the tree;
**            (C) start = origin = any op: that op and the arguments after
**                it in its parent's list, with everything below them, and
**                no op outside (not the earlier arguments, not the parent,
**                nothing after the parent)
** Contract:  pstree.c:155-167 (depth-first order; "Return NULL when
**            reaching "origin" or when walking up from root").
**            (A) is the one caller a kernel build has (CONFIG_ACPI_DEBUGGER):
**            dbdisply.c:381-427 climbs from the op being single-stepped to
**            the root, walks from there with that op as origin and prints
**            the number of ops visited as "Method contains: N AML Opcodes";
**            dswexec.c:363 calls the debugger for an op whose later
**            siblings are not parsed yet, hence the rightmost path.
**            (B) dbutils.c:338-394 and (C) dbutils.c:370-377, which starts
**            at a method's second argument to patch every op after it in
**            the method, are under ACPI_OBSOLETE_FUNCTIONS: not compiled,
**            but they are the code this origin rule was written for
** Inputs:    a tree of 1..40 ops built by acpi_ps_append_arg (common.h);
**            origin / start as the pattern says, drawn over every position
** Would catch: a walk that never returns NULL (the step count is bounded
**            here, so a cycle fails at once instead of at the timeout); a
**            subtree skipped when climbing several levels at once; a walk
**            stopped before the last op (a wrong count in the debugger) or
**            running on into the parent's siblings; a leaf's value union
**            followed as a pointer (ASan)
** Artifact risk: in (C), for a start that is not the last argument of its
**            parent, the expected set includes the later arguments.  That
**            is what dbutils.c:370-377 was written to get and what the code
**            does; the header comment's "Root of subtree to search" alone
**            would suggest the walk stays below start.  (C) has no compiled
**            caller: a failure there is a contract finding, not a live bug */

#include "common.h"

static void
test_depth_next_walk (hegel_testcase *tc)
{
  struct pst_tree          *t = pst_draw_tree (tc);
  union acpi_parse_object  *op;
  int                       want[PST_MAX_NODES];
  int                       nwant = 0;
  int                       steps = 0;
  int                       pattern, origin, start, k;
  char                      note[96];

  pattern = hegel_draw_int (tc, 0, 2);
  if (pattern == 0) {
    /* (A): down the rightmost path from the root, any number of levels */
    int depth = hegel_draw_int (tc, 0, t->n - 1);

    origin = 0;
    while (depth-- > 0 && t->nchild[origin] > 0)
      origin = t->child[origin][t->nchild[origin] - 1];
    start = 0;
  } else if (pattern == 1) {
    origin = start = 0;
  } else {
    origin = start = hegel_draw_int (tc, 0, t->n - 1);
  }

  /* Expected visit order, by plain recursion on the model. */
  if (start == 0) {
    pst_preorder_from (t, 0, want, &nwant);     /* the whole tree */
  } else {
    int p = t->parent[start];
    int seen_start = 0;

    for (k = 0; k < t->nchild[p]; k++) {
      if (t->child[p][k] == start)
        seen_start = 1;
      if (seen_start)
        pst_preorder_from (t, t->child[p][k], want, &nwant);
    }
  }

  pst_note_tree (tc, t);
  snprintf (note, sizeof (note),
            "pattern %c: start = node %d, origin = node %d, expecting %d ops",
            "ABC"[pattern], start, origin, nwant);
  hegel_note (tc, note);

  for (op = t->op[start]; op != NULL;
       op = acpi_ps_get_depth_next (t->op[origin], op)) {
    int got = pst_index_of (t, op);

    HEGEL_ASSERT (steps < nwant,
                  "pattern %c, start %d, origin %d: step %d returned node %d "
                  "after all %d expected ops were visited "
                  "(-2 = not an op of the tree)",
                  "ABC"[pattern], start, origin, steps, got, nwant);
    HEGEL_ASSERT (got == want[steps],
                  "pattern %c, start %d, origin %d: step %d visited node %d, "
                  "expected node %d (-2 = not an op of the tree)",
                  "ABC"[pattern], start, origin, steps, got, want[steps]);
    steps++;
  }

  HEGEL_ASSERT (steps == nwant,
                "pattern %c, start %d, origin %d: walk ended after %d ops, "
                "expected %d", "ABC"[pattern], start, origin, steps, nwant);

  pst_free_tree (t);
}

int
main (void)
{
  hegel_run_test_n (test_depth_next_walk, 2000);
  return 0;
}
