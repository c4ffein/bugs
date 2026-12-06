/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    drivers/acpi/acpica/pstree.c  acpi_ps_append_arg(), acpi_ps_get_arg()
** Property:  an argument list stays a list when it grows past 255 ops, the
**            most the u8 common.arg_list_length can count: the ops are linked
**            in the order they were appended, each with common.parent == op
**            and its value untouched, the list ends in NULL, and
**            acpi_ps_get_arg (op, i) is the i-th op for the indices on both
**            sides of 255 / 256 and NULL from the count on.  While the count
**            fits (<= 255), common.arg_list_length equals it
** Contract:  pstree.c:80-91 and :126-150 (append at the end of the list, set
**            the parent of every op linked after arg), :24-35 and :69-77
**            (the Nth argument, NULL if it does not exist); aclocal.h:763
**            ("Number of elements in the arg list").  Callers: psobject.c:380
**            appends every op the parser creates to its parent scope, and
**            psloop.c:123 every parsed argument, so a Scope, Device or
**            variable Package with several hundred sub-ops is ordinary AML
**            (acopcode.h: their last argument is a TERMLIST / OBJLIST /
**            DATAOBJLIST, with no bound on its length)
** Inputs:    one container op; 1..600 leaf ops, the count drawn around
**            253..258 half of the time; appended one op per call (the
**            parser's way) or in hand-linked chains of drawn lengths, so a
**            single call can cross 255
** Would catch: a tail lookup or a get_arg that trusts the wrapped u8 count
**            instead of walking the links (ops lost, or linked after the wrong
**            element, from the 256th on); parents set for the first 255 ops
**            only; a count that is already wrong below 256
** Artifact risk: none known.  Above 255 ops the count field is NOT asserted:
**            it wraps by its type (the wiki's one suspect), and its only
**            reader, psobject.c:388, looks at operators with a target, which
**            have a handful of arguments.  This test checks that nothing else
**            depends on it */

#include "common.h"

#define MAX_LIST  600

/* acpi_ps_get_arg (op, i) against the plain array: args[i], or NULL from n on. */
static void
check_at (union acpi_parse_object *op, union acpi_parse_object **args, int n, int i)
{
  union acpi_parse_object *want = (i < n) ? args[i] : NULL;
  union acpi_parse_object *got = acpi_ps_get_arg (op, (u32) i);

  HEGEL_ASSERT (got == want,
                "acpi_ps_get_arg (op, %d) with %d args returned %s, expected %s",
                i, n, got ? "an op that is not the one appended there" : "NULL",
                want ? "the op appended at that position" : "NULL");
}

static void
test_append_past_u8_count (hegel_testcase *tc)
{
  union acpi_parse_object **args;
  union acpi_parse_object  *op, *a;
  char                      note[96];
  u16                       opcode;
  int                       n, one_by_one, probe;
  int                       done = 0;
  int                       i;

  opcode = pst_draw_container_opcode (tc);
  if (hegel_draw_bool (tc))
    n = hegel_draw_int (tc, 253, 258);          /* around the u8 limit */
  else
    n = hegel_draw_int (tc, 1, MAX_LIST);
  one_by_one = hegel_draw_bool (tc);
  probe = hegel_draw_int (tc, 0, n - 1);

  snprintf (note, sizeof (note), "op opcode 0x%x, %d args, %s, probe index %d",
            (unsigned) opcode, n,
            one_by_one ? "one op per append" : "appended in chains", probe);
  hegel_note (tc, note);

  /* Leaves with a recognisable value each: read as a pointer it is wild. */
  args = hegel_alloc (tc, (size_t) n * sizeof (*args));
  op = pst_new_op (opcode);
  for (i = 0; i < n; i++) {
    args[i] = pst_new_op (AML_DWORD_OP);
    args[i]->common.value.integer = 0xFFFFFFFFull - (u64) i;
  }

  pst_error_count = 0;
  while (done < n) {
    int len = one_by_one ? 1 : hegel_draw_int (tc, 1, n - done);

    for (i = done; i + 1 < done + len; i++)
      args[i]->common.next = args[i + 1];       /* a chain, parents unset */
    acpi_ps_append_arg (op, args[done]);
    done += len;
  }

  /* The list, by its links. */
  a = op->common.value.arg;
  for (i = 0; i < n; i++) {
    HEGEL_ASSERT (a == args[i],
                  "with %d args appended, link %d of the list is %s", n, i,
                  a ? "not the op appended at that position" : "NULL (list too short)");
    HEGEL_ASSERT (a->common.parent == op,
                  "arg %d of %d: common.parent is not the op it was appended to",
                  i, n);
    HEGEL_ASSERT (a->common.value.integer == 0xFFFFFFFFull - (u64) i
                  && a->common.aml_opcode == AML_DWORD_OP,
                  "arg %d of %d: opcode or value changed (value now 0x%llx)",
                  i, n, (unsigned long long) a->common.value.integer);
    a = a->common.next;
  }
  HEGEL_ASSERT (a == NULL, "the list does not end after its %d args", n);

  /* The list, by position: both ends, a drawn index, and around 255 / 256
  ** whether or not the list is that long. */
  check_at (op, args, n, 0);
  check_at (op, args, n, probe);
  check_at (op, args, n, n - 1);
  check_at (op, args, n, n);
  for (i = 253; i <= 258; i++)
    check_at (op, args, n, i);

  if (n <= 255)
    HEGEL_ASSERT (op->common.arg_list_length == n,
                  "arg_list_length is %u with %d args in the list",
                  (unsigned) op->common.arg_list_length, n);

  HEGEL_ASSERT (op->common.aml_opcode == opcode && op->common.parent == NULL
                && op->common.next == NULL,
                "appending changed the op's own opcode, parent or next");
  HEGEL_ASSERT (pst_error_count == 0,
                "acpi_error was called %u times for valid opcodes",
                pst_error_count);

  for (i = 0; i < n; i++)
    free (args[i]);
  free (op);
}

int
main (void)
{
  hegel_run_test_n (test_append_past_u8_count, 500);
  return 0;
}
