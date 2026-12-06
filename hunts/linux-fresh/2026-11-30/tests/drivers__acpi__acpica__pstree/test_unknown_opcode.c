/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    drivers/acpi/acpica/pstree.c  acpi_ps_get_arg(),
**            acpi_ps_append_arg()  (with psopinfo.c acpi_ps_get_opcode_info)
** Property:  for an op whose opcode is not an AML opcode, acpi_ps_get_arg
**            returns NULL whatever its value union holds, and
**            acpi_ps_append_arg reports "Invalid AML Opcode" exactly once
**            and links nothing: op and arg are left byte for byte as they
**            were.  acpi_ps_append_arg (NULL, arg) does nothing at all
** Contract:  pstree.c:50-58 ("Invalid opcode or ASCII character ...
**            return (NULL)"), :101-115 (the NULL-op return; ACPI_ERROR
**            "Invalid AML Opcode" then return); psopinfo.c:31 ("This
**            procedure must ALWAYS return a valid pointer") and :43-62: one
**            byte opcodes go through acpi_gbl_short_op_index, 0x5Bxx with
**            xx <= 0x88 through acpi_gbl_long_op_index, anything else is
**            unknown.  Caller dswload.c:377 passes
**            acpi_ps_get_parent_scope's result as op without testing it
** Inputs:    opcode: a one-byte value the ACPI specification leaves
**            unassigned (0x02-0x05, 0xAA-0xCB, 0xCD-0xFE), 0x5B00 | xx with
**            xx unassigned (0x03-0x11) or past the table (0x89-0xFF), or a
**            16-bit value whose high byte is neither 0x00 nor 0x5B.  The
**            op's value union holds a pointer to a real op or any integer
** Would catch: a hole in the two index tables read as a valid opcode with
**            AML_HAS_ARGS; an index past acpi_gbl_long_op_index for xx >
**            0x88 (ASan / UBSan bounds); the class test dropped from either
**            function, so that a stray value is walked as an argument list
** Artifact risk: the parser does not create ops for unknown opcodes
**            (psobject.c acpi_ps_get_aml_opcode skips them), so this is the
**            defensive branch of pstree.c, not a state a DSDT can reach.
**            ASCII and prefix characters (class ASCII / PREFIX, which the
**            table marks AML_HAS_ARGS) are left out: the comment at
**            pstree.c:55 mentions them but the code does not reject them,
**            and no op ever carries such an opcode */

#include "common.h"

static u16
draw_unknown_opcode (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 5)) {
  case 0:
    return (u16) hegel_draw_int (tc, 0x02, 0x05);
  case 1:
    return (u16) hegel_draw_int (tc, 0xAA, 0xCB);
  case 2:
    return (u16) hegel_draw_int (tc, 0xCD, 0xFE);
  case 3:
    return (u16) (0x5B00 | hegel_draw_int (tc, 0x03, 0x11));
  case 4:
    /* just past MAX_EXTENDED_OPCODE (0x88), or anywhere up to 0xFF */
    if (hegel_draw_bool (tc))
      return (u16) 0x5B89;
    return (u16) (0x5B00 | hegel_draw_int (tc, 0x89, 0xFF));
  default: {
    int hi = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0x01, 0x5A)
                                  : hegel_draw_int (tc, 0x5C, 0xFF);
    int lo = hegel_draw_int (tc, 0x00, 0xFF);

    return (u16) ((hi << 8) | lo);
  }
  }
}

static void
test_unknown_opcode (hegel_testcase *tc)
{
  unsigned char             op_before[sizeof (struct acpi_parse_obj_common)];
  unsigned char             arg_before[sizeof (union acpi_parse_object)];
  unsigned char             decoy_before[sizeof (struct acpi_parse_obj_common)];
  union acpi_parse_object  *op, *arg, *decoy;
  size_t                    arg_size;
  char                      note[96];
  u16                       opcode;
  u32                       argn;
  int                       has_decoy;

  opcode = draw_unknown_opcode (tc);

  /* Allocated by hand at the generic size: pst_new_op would ask the table
  ** under test how big an op with this opcode is. */
  op = pst_calloc (1, sizeof (struct acpi_parse_obj_common));
  decoy = pst_new_op (AML_BYTE_OP);
  if (op == NULL) {
    hegel_health_fail ("out of memory");
    abort ();
  }
  op->common.descriptor_type = ACPI_DESC_TYPE_PARSER;
  op->common.aml_opcode = opcode;
  op->common.flags = ACPI_PARSEOP_GENERIC;

  /* The worst the value union can hold for a missing check: a pointer to
  ** a real op (a NULL test passes, the walk goes on), or any integer. */
  has_decoy = hegel_draw_bool (tc);
  if (has_decoy)
    op->common.value.arg = decoy;
  else
    op->common.value.integer = hegel_draw_u64 (tc, 0, UINT64_MAX);

  if (hegel_draw_bool (tc))
    arg = pst_draw_leaf_op (tc);
  else
    arg = pst_new_op (pst_draw_container_opcode (tc));
  arg_size = pst_op_size (arg->common.aml_opcode);

  argn = (u32) hegel_draw_int (tc, 0, 3);

  memcpy (op_before, op, sizeof (op_before));
  memcpy (decoy_before, decoy, sizeof (decoy_before));
  memcpy (arg_before, arg, arg_size);

  snprintf (note, sizeof (note), "opcode 0x%x, value %s, argn %u",
            (unsigned) opcode, has_decoy ? "points at an op" : "is an integer",
            (unsigned) argn);
  hegel_note (tc, note);

  HEGEL_ASSERT (acpi_ps_get_arg (op, argn) == NULL,
                "acpi_ps_get_arg (op with unknown opcode 0x%x, %u) is not NULL",
                (unsigned) opcode, (unsigned) argn);

  pst_error_count = 0;
  acpi_ps_append_arg (op, arg);

  HEGEL_ASSERT (pst_error_count == 1,
                "acpi_ps_append_arg on unknown opcode 0x%x reported %u errors, "
                "not the one \"Invalid AML Opcode\"",
                (unsigned) opcode, pst_error_count);
  HEGEL_ASSERT (memcmp (op, op_before, sizeof (op_before)) == 0,
                "acpi_ps_append_arg changed an op with unknown opcode 0x%x",
                (unsigned) opcode);
  HEGEL_ASSERT (memcmp (arg, arg_before, arg_size) == 0,
                "acpi_ps_append_arg on unknown opcode 0x%x changed the arg",
                (unsigned) opcode);
  HEGEL_ASSERT (memcmp (decoy, decoy_before, sizeof (decoy_before)) == 0,
                "acpi_ps_append_arg on unknown opcode 0x%x changed the op its "
                "value pointed at", (unsigned) opcode);
  HEGEL_ASSERT (acpi_ps_get_arg (op, argn) == NULL,
                "after an append, acpi_ps_get_arg (unknown opcode 0x%x, %u) "
                "is not NULL", (unsigned) opcode, (unsigned) argn);

  /* No op to append to (dswload.c:377 when there is no parent scope). */
  acpi_ps_append_arg (NULL, arg);
  HEGEL_ASSERT (pst_error_count == 1,
                "acpi_ps_append_arg (NULL, arg) reported an error");
  HEGEL_ASSERT (memcmp (arg, arg_before, arg_size) == 0,
                "acpi_ps_append_arg (NULL, arg) changed the arg");

  free (op);
  free (arg);
  free (decoy);
}

int
main (void)
{
  hegel_run_test_n (test_unknown_opcode, 2000);
  return 0;
}
