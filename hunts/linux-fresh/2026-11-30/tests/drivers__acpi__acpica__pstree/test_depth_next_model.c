/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    drivers/acpi/acpica/pstree.c  acpi_ps_get_depth_next()
** Property:  for every op of a parse tree and every origin (NULL, or any
**            op of the tree), acpi_ps_get_depth_next (origin, op) is the
**            op that follows `op` in the depth-first order of the whole
**            tree (parent, then its arguments in list order), except that
**            a walk never climbs out of the op that holds origin: when
**            `op` is below origin's parent and the next op in depth-first
**            order is not, the result is NULL.  With origin NULL or the
**            root, that is the plain depth-first successor, NULL after the
**            last op.  acpi_ps_get_depth_next (origin, NULL) is NULL
** Contract:  pstree.c:155-167 ("Get next op in tree (walking the tree in
**            depth-first order).  Return NULL when reaching "origin" or
**            when walking up from root") and :210-214 ("Reached parent of
**            origin, end search").  The callers fix what "reaching origin"
**            has to mean: dbdisply.c:381-427 (the one compiled caller,
**            CONFIG_ACPI_DEBUGGER) starts at the root with origin an op
**            deep inside and counts the ops; dbutils.c:394 walks a whole
**            tree from its root, and dbutils.c:370-377 starts at a method's
**            second argument and needs every op after it inside the method,
**            i.e. the later siblings and their subtrees too, and nothing
**            outside the method (both under ACPI_OBSOLETE_FUNCTIONS: not
**            compiled, but the code this rule was written for)
** Inputs:    a tree of 1..40 ops built by acpi_ps_append_arg (common.h):
**            containers with and without sub-ops, leaves whose value union
**            holds integers (all-ones on purpose) or char pointers; origin
**            NULL, the root, or any other op; then every op as `op`
** Would catch: a subtree skipped or entered twice when climbing more than
**            one level; a walk that leaves origin's parent, or stops one
**            level early; a leaf's value read as its first argument
**            (ASan); a result that is not an op of the tree
** Artifact risk: the model is the recursive depth-first order on plain
**            arrays plus one rule read from the code and the callers, not
**            from the header comment alone, which calls origin the "Root of
**            subtree to search" although a walk also visits origin's later
**            siblings (dbutils.c:370-377 depends on that); see the wiki */

#include "common.h"

/* What the walk should return: a node index, or -1 for NULL. */
static int
model_next (const struct pst_tree *t, int origin, int op)
{
  int succ = (t->pos[op] + 1 < t->n) ? t->pre[t->pos[op] + 1] : -1;
  int limit = (origin >= 0) ? t->parent[origin] : -1;

  if (limit < 0)                                /* no origin, or origin is the root */
    return succ;
  if (!pst_is_strictly_below (t, op, limit))    /* not inside origin's parent yet */
    return succ;
  if (succ >= 0 && pst_is_strictly_below (t, succ, limit))
    return succ;
  return -1;                                    /* would climb out of origin's parent */
}

static void
test_depth_next_model (hegel_testcase *tc)
{
  struct pst_tree          *t = pst_draw_tree (tc);
  union acpi_parse_object  *origin_op;
  char                      note[64];
  int                       origin, i;

  /* origin: NULL, the root, or anywhere */
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:
    origin = -1;
    break;
  case 1:
    origin = 0;
    break;
  default:
    origin = hegel_draw_int (tc, 0, t->n - 1);
    break;
  }
  origin_op = (origin >= 0) ? t->op[origin] : NULL;

  pst_note_tree (tc, t);
  snprintf (note, sizeof (note), "origin = node %d (-1 = NULL)", origin);
  hegel_note (tc, note);

  HEGEL_ASSERT (acpi_ps_get_depth_next (origin_op, NULL) == NULL,
                "acpi_ps_get_depth_next (origin, NULL) is not NULL");

  for (i = 0; i < t->n; i++) {
    int want = model_next (t, origin, i);
    int got = pst_index_of (t, acpi_ps_get_depth_next (origin_op, t->op[i]));

    HEGEL_ASSERT (got == want,
                  "acpi_ps_get_depth_next (node %d, node %d) returned node %d, "
                  "expected node %d (-1 = NULL, -2 = not an op of the tree)",
                  origin, i, got, want);
  }

  pst_free_tree (t);
}

int
main (void)
{
  hegel_run_test_n (test_depth_next_model, 2000);
  return 0;
}
