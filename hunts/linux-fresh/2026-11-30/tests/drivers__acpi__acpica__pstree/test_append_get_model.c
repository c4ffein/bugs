/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    drivers/acpi/acpica/pstree.c  acpi_ps_append_arg(), acpi_ps_get_arg()
** Property:  an op's argument list behaves like a plain array that only
**            grows at its end: after any sequence of appends (one op, a
**            chain of ops linked through common.next, or NULL),
**            acpi_ps_get_arg (op, i) is the i-th op ever appended, NULL from
**            i == count on; every appended op has common.parent == op; the
**            list ends in NULL; common.arg_list_length == count; nothing
**            else in the op or in the appended ops changes
** Contract:  pstree.c:80-91 ("Append an argument to an op's argument list
**            (a NULL arg is OK)"), :143 ("Set the parent in this arg and any
**            args linked after it"), :24-35 ("NULL if argument does not
**            exist"); aclocal.h:763 ("Number of elements in the arg list").
**            Callers: psloop.c:123 appends one op per parsed argument;
**            psargs.c:908-913 hands over a field list chained by hand
**            (parents unset); psobject.c:184 + :238 collect args on a
**            temporary op and move the whole list to the named op;
**            dsfield.c:139-143, :586-598 and dsopcode.c:738 then address
**            arguments by position (acpi_ps_get_arg (op, 2), (op, 4))
** Inputs:    one op with an opcode the parser gives sub-ops to; 0..12
**            appends of 0..4 ops each (at most 48 arguments: far below 256,
**            where the u8 arg_list_length cannot hold the count any more)
** Would catch: parent set on the head of a chain only; the count going up
**            by one per call instead of one per op; a chain appended after
**            the wrong element when the list is not empty; get_arg off by
**            one; a moved list keeping its old parent
** Artifact risk: ops are allocated at the size acpi_ps_alloc_op gives them
**            (common.h), smaller than the union: the kernel does the same */

#include "common.h"

#define MAX_STEPS   12
#define MAX_CHAIN    4
#define MAX_ARGS    (MAX_STEPS * MAX_CHAIN)

struct arg_model {
  union acpi_parse_object  *op;
  u16                       opcode;
  u64                       value;      /* value.integer when it was appended */
};

static int
model_index (const struct arg_model *model, int n, const union acpi_parse_object *p)
{
  int i;

  if (p == NULL)
    return -1;
  for (i = 0; i < n; i++)
    if (model[i].op == p)
      return i;
  return -2;
}

/* One fresh op to append: a container (it will have no sub-ops of its own)
** or a leaf with data in its value union. */
static union acpi_parse_object *
draw_arg_op (hegel_testcase *tc)
{
  if (hegel_draw_bool (tc))
    return pst_new_op (pst_draw_container_opcode (tc));
  return pst_draw_leaf_op (tc);
}

static void
check_list (const union acpi_parse_object *outer,
            const union acpi_parse_object *sibling,
            union acpi_parse_object *op, u16 opcode,
            const struct arg_model *model, int n, u32 past)
{
  int i;

  for (i = 0; i < n; i++) {
    union acpi_parse_object *got = acpi_ps_get_arg (op, (u32) i);

    HEGEL_ASSERT (got == model[i].op,
                  "acpi_ps_get_arg (op, %d) with %d args: got arg #%d "
                  "(-1 = NULL, -2 = not an arg of this op)",
                  i, n, model_index (model, n, got));
    HEGEL_ASSERT (model[i].op->common.parent == op,
                  "arg %d of %d: common.parent is not the op it was appended to",
                  i, n);
    HEGEL_ASSERT (model[i].op->common.next == (i + 1 < n ? model[i + 1].op : NULL),
                  "arg %d of %d: common.next is arg #%d, not the next one "
                  "appended (or NULL after the last)",
                  i, n, model_index (model, n, model[i].op->common.next));
    HEGEL_ASSERT (model[i].op->common.aml_opcode == model[i].opcode,
                  "arg %d of %d: opcode changed from 0x%x to 0x%x", i, n,
                  (unsigned) model[i].opcode,
                  (unsigned) model[i].op->common.aml_opcode);
    HEGEL_ASSERT (model[i].op->common.value.integer == model[i].value,
                  "arg %d of %d: value changed from 0x%llx to 0x%llx", i, n,
                  (unsigned long long) model[i].value,
                  (unsigned long long) model[i].op->common.value.integer);
  }

  HEGEL_ASSERT (acpi_ps_get_arg (op, (u32) n) == NULL,
                "acpi_ps_get_arg (op, %d) with %d args is not NULL", n, n);
  HEGEL_ASSERT (acpi_ps_get_arg (op, past) == NULL,
                "acpi_ps_get_arg (op, %u) with %d args is not NULL",
                (unsigned) past, n);

  HEGEL_ASSERT (op->common.value.arg == (n ? model[0].op : NULL),
                "with %d args, value.arg is not the first one (or NULL)", n);
  HEGEL_ASSERT (op->common.arg_list_length == n,
                "arg_list_length is %u with %d args in the list",
                (unsigned) op->common.arg_list_length, n);

  HEGEL_ASSERT (op->common.parent == outer && op->common.next == sibling,
                "appending changed the op's own parent or next pointer");
  HEGEL_ASSERT (op->common.aml_opcode == opcode
                && op->common.descriptor_type == ACPI_DESC_TYPE_PARSER
                && op->common.aml == NULL && op->common.node == NULL,
                "appending changed the op's opcode, descriptor type, aml or node");
}

static void
test_append_get (hegel_testcase *tc)
{
  struct arg_model          model[MAX_ARGS];
  union acpi_parse_object  *op, *outer, *sibling;
  u16                       opcode;
  char                      note[96];
  int                       n = 0;
  int                       steps, s, i;

  opcode = pst_draw_container_opcode (tc);
  op = pst_new_op (opcode);

  /* The op sits somewhere in a tree: these two links are not append's to
  ** touch.  (Set by hand: `outer` does not list `op`, nothing follows them.) */
  outer = pst_new_op (AML_SCOPE_OP);
  sibling = pst_new_op (AML_NOOP_OP);
  op->common.parent = outer;
  op->common.next = sibling;

  snprintf (note, sizeof (note), "op opcode 0x%x", (unsigned) opcode);
  hegel_note (tc, note);

  pst_error_count = 0;
  check_list (outer, sibling, op, opcode, model, 0, 0);

  steps = hegel_draw_int (tc, 0, MAX_STEPS);
  for (s = 0; s < steps; s++) {
    union acpi_parse_object  *chain = NULL;
    union acpi_parse_object  *tail = NULL;
    union acpi_parse_object  *scratch = NULL;
    int                       len, via_scratch;
    u32                       past;

    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    len = hegel_draw_int (tc, 0, MAX_CHAIN);    /* 0: append a NULL arg */
    via_scratch = hegel_draw_bool (tc);

    /* psobject.c:160-238: args are first collected on another op, then the
    ** whole list (parents pointing at that op) is appended to this one. */
    if (via_scratch)
      scratch = pst_new_op (pst_draw_container_opcode (tc));

    for (i = 0; i < len; i++) {
      union acpi_parse_object *a = draw_arg_op (tc);

      model[n + i].op = a;
      model[n + i].opcode = a->common.aml_opcode;
      model[n + i].value = a->common.value.integer;
      if (via_scratch) {
        acpi_ps_append_arg (scratch, a);
      } else if (tail) {
        tail->common.next = a;                  /* psargs.c:908-913 */
      } else {
        chain = a;
      }
      tail = a;
    }
    if (via_scratch)
      chain = scratch->common.value.arg;

    /* An index past the end: just past, far past, or the largest u32. */
    if (hegel_draw_bool (tc))
      past = ACPI_UINT32_MAX;
    else
      past = (u32) hegel_draw_u64 (tc, (uint64_t) (n + len), 0xFFFFFFFFull);
    hegel_stop_span (tc, 0);

    snprintf (note, sizeof (note), "step %d: %d args, appending %d (%s)",
              s, n, len, via_scratch ? "list moved from another op" : "hand-linked");
    hegel_note (tc, note);

    acpi_ps_append_arg (op, chain);
    n += len;
    free (scratch);

    check_list (outer, sibling, op, opcode, model, n, past);
  }

  HEGEL_ASSERT (pst_error_count == 0,
                "acpi_error was called %u times for valid opcodes",
                pst_error_count);

  for (i = 0; i < n; i++)
    free (model[i].op);
  free (op);
  free (outer);
  free (sibling);
}

int
main (void)
{
  hegel_run_test_n (test_append_get, 2000);
  return 0;
}
