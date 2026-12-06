/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    drivers/acpi/acpica/pstree.c  acpi_ps_get_arg(),
**            acpi_ps_append_arg(), acpi_ps_get_depth_next()
** Property:  an op whose value union holds data (an integer constant, a
**            field size, a string or name pointer) or nothing has no
**            argument list: acpi_ps_get_arg returns NULL for every index,
**            acpi_ps_append_arg changes neither the op nor the op it was
**            asked to append and reports no error, and a depth-first walk
**            finds nothing below it
** Contract:  pstree.c:60-67 and :117-124 ("Check if this opcode requires
**            argument sub-objects ... Has no linked argument objects");
**            aclocal.h:733-740: value.arg shares its storage with
**            value.integer / size / string / name, so reading it for such
**            an op is reading data as a pointer.  The parser fills those
**            members in psargs.c (acpi_ps_get_next_simple_arg :400-490,
**            acpi_ps_get_next_namepath :251/:378, acpi_ps_get_next_field
**            :647-700); pswalk.c:72 and psargs.c:819 call
**            acpi_ps_get_arg (op, 0) on every op of a tree, leaves included,
**            and free or descend into whatever comes back
** Inputs:    one leaf op from common.h's list (built from the grammar and
**            from psargs.c, not from the AML_HAS_ARGS flag under test),
**            its value filled as the parser fills it, all-ones integers
**            drawn on purpose; an index 0..5, or large
** Would catch: a flag test that lets a constant, string, name path or
**            field op through (value read as a pointer: ASan stops at the
**            dereference, or the NULL assert fires first); an append that
**            overwrites a constant's value with an op pointer; a table row
**            for one of these opcodes gaining AML_HAS_ARGS by mistake
** Artifact risk: the leaf list is this test's reading of the grammar; if a
**            listed opcode did take sub-ops in the parser, the test would
**            be wrong, not the kernel (each entry names its psargs.c source
**            in common.h) */

#include "common.h"

static void
test_leaf_has_no_args (hegel_testcase *tc)
{
  unsigned char             op_before[sizeof (union acpi_parse_object)];
  unsigned char             arg_before[sizeof (union acpi_parse_object)];
  union acpi_parse_object  *op, *arg;
  size_t                    op_size, arg_size;
  char                      note[96];
  u32                       argn;

  op = pst_draw_leaf_op (tc);
  if (hegel_draw_bool (tc))
    arg = pst_draw_leaf_op (tc);
  else
    arg = pst_new_op (pst_draw_container_opcode (tc));

  if (hegel_draw_bool (tc))
    argn = (u32) hegel_draw_int (tc, 0, 5);
  else
    argn = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFull);

  op_size = pst_op_size (op->common.aml_opcode);
  arg_size = pst_op_size (arg->common.aml_opcode);
  memcpy (op_before, op, op_size);
  memcpy (arg_before, arg, arg_size);

  snprintf (note, sizeof (note), "leaf opcode 0x%x value 0x%llx, arg opcode 0x%x, argn %u",
            (unsigned) op->common.aml_opcode,
            (unsigned long long) op->common.value.integer,
            (unsigned) arg->common.aml_opcode, (unsigned) argn);
  hegel_note (tc, note);

  pst_error_count = 0;

  HEGEL_ASSERT (acpi_ps_get_arg (op, argn) == NULL,
                "acpi_ps_get_arg (leaf 0x%x, %u) is not NULL",
                (unsigned) op->common.aml_opcode, (unsigned) argn);

  acpi_ps_append_arg (op, arg);

  HEGEL_ASSERT (memcmp (op, op_before, op_size) == 0,
                "acpi_ps_append_arg changed a leaf op (opcode 0x%x, value now 0x%llx)",
                (unsigned) op->common.aml_opcode,
                (unsigned long long) op->common.value.integer);
  HEGEL_ASSERT (memcmp (arg, arg_before, arg_size) == 0,
                "acpi_ps_append_arg on a leaf op (opcode 0x%x) changed the arg",
                (unsigned) op->common.aml_opcode);
  HEGEL_ASSERT (pst_error_count == 0,
                "acpi_ps_append_arg reported an error for valid opcode 0x%x",
                (unsigned) op->common.aml_opcode);
  HEGEL_ASSERT (acpi_ps_get_arg (op, argn) == NULL,
                "after an append, acpi_ps_get_arg (leaf 0x%x, %u) is not NULL",
                (unsigned) op->common.aml_opcode, (unsigned) argn);

  /* Alone (no parent, no next), a leaf is a whole walk: nothing follows. */
  HEGEL_ASSERT (acpi_ps_get_depth_next (NULL, op) == NULL,
                "acpi_ps_get_depth_next (NULL, lone leaf 0x%x) is not NULL",
                (unsigned) op->common.aml_opcode);
  HEGEL_ASSERT (acpi_ps_get_depth_next (op, op) == NULL,
                "acpi_ps_get_depth_next (leaf, leaf) for lone leaf 0x%x is not NULL",
                (unsigned) op->common.aml_opcode);

  free (op);
  free (arg);
}

int
main (void)
{
  hegel_run_test_n (test_leaf_has_no_args, 2000);
  return 0;
}
