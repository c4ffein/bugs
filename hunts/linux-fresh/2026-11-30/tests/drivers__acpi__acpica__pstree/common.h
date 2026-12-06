/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by the pstree tests.
**
** What is compiled: drivers/acpi/acpica/pstree.c (the target) and the two
** files it cannot be separated from: psopinfo.c (acpi_ps_get_opcode_info,
** which every pstree function calls first) and psopcode.c (the opcode table
** that function indexes).  All three are #included from the kernel checkout,
** unmodified, so they are built with the sanitizers.
**
** Configuration: ACPICA's user-space branch (no __KERNEL__), exactly as
** tools/power/acpi builds it; none of ACPI_DEBUG_OUTPUT, ACPI_DISASSEMBLER,
** ACPI_DEBUGGER, ACPI_ASL_COMPILER (the kernel's default: CONFIG_ACPI_DEBUG
** and CONFIG_ACPI_DEBUGGER off), so union acpi_parse_object has the layout
** of a default kernel build and ACPI_FUNCTION_TRACE / ASL_CV_* are empty.
** Error messages stay on (the kernel never defines ACPI_NO_ERROR_MESSAGES
** with CONFIG_ACPI): acpi_error() is the one function that has to be
** provided, and it counts its calls here.
**
** What the tests build on:
**   - pst_new_op(): an op of the size acpi_ps_alloc_op() gives it
**     (psutils.c:85: "Allocate the minimum required size object"), so ASan
**     sees any access past struct acpi_parse_obj_common on a generic op.
**   - two opcode lists taken from the AML grammar and from where the parser
**     stores things, NOT from the AML_HAS_ARGS flag pstree.c consults:
**     "containers" (ops the parser hangs sub-ops on, psloop.c:93-125) and
**     "leaves" (ops whose value union holds data or nothing, psargs.c:
**     acpi_ps_get_next_simple_arg, _namepath, _field).
**   - struct pst_tree: a random parse tree, built with acpi_ps_append_arg
**     the way the parser builds one, next to a plain-array model of it.
*/
#ifndef PSTREE_COMMON_H
#define PSTREE_COMMON_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

/* The ACPICA headers, in the order psopinfo.c includes them. */
#include <acpi/acpi.h>
#include "accommon.h"
#include "acparser.h"
#include "acopcode.h"
#include "amlcode.h"
#include "acconvert.h"

/* ---- acpi_error: utxferror.c in the kernel; a counter here ---- */

static unsigned int pst_error_count;

void ACPI_INTERNAL_VAR_XFACE
acpi_error (const char *module_name, u32 line_number, const char *format, ...)
{
  (void) module_name;
  (void) line_number;
  (void) format;
  pst_error_count++;
}

/* ---- the kernel code ----
** Each file starts with ACPI_MODULE_NAME("..."), which defines a static
** _acpi_module_name: three files in one translation unit would define it
** three times.  Renaming the identifier per file keeps every file's text
** as it is (AE_INFO expands to the same renamed identifier). */

#define _acpi_module_name pst_module_name_psopcode
#include "psopcode.c"
#undef _acpi_module_name

#define _acpi_module_name pst_module_name_psopinfo
#include "psopinfo.c"
#undef _acpi_module_name

#define _acpi_module_name pst_module_name_pstree
#include "pstree.c"
#undef _acpi_module_name

/* ---- opcode lists (the tests' oracle for "has an argument list") ---- */

/* Ops the parser gives sub-ops to: scopes, packages, control flow,
** operators with operands, the internal method call and connection ops. */
static const u16 pst_container_opcodes[] = {
  AML_SCOPE_OP, AML_DEVICE_OP, AML_METHOD_OP, AML_NAME_OP, AML_FIELD_OP,
  AML_PACKAGE_OP, AML_VARIABLE_PACKAGE_OP, AML_BUFFER_OP,
  AML_IF_OP, AML_ELSE_OP, AML_WHILE_OP, AML_RETURN_OP,
  AML_STORE_OP, AML_ADD_OP, AML_INDEX_OP, AML_NOTIFY_OP,
  AML_INT_METHODCALL_OP, AML_INT_CONNECTION_OP
};
#define PST_N_CONTAINERS \
  ((int) (sizeof (pst_container_opcodes) / sizeof (pst_container_opcodes[0])))

/* What the parser keeps in a leaf's value union. */
enum pst_value_kind {
  PST_V_NONE,                   /* nothing: the union stays zero */
  PST_V_INT,                    /* value.integer, up to `mask` */
  PST_V_SIZE,                   /* value.size */
  PST_V_STR                     /* value.string / value.name: a char pointer */
};

struct pst_leaf_kind {
  u16                 opcode;
  enum pst_value_kind kind;
  u64                 mask;
};

static const struct pst_leaf_kind pst_leaf_kinds[] = {
  /* psargs.c acpi_ps_get_next_simple_arg: constants and strings */
  { AML_BYTE_OP,               PST_V_INT,  0xFFull },
  { AML_WORD_OP,               PST_V_INT,  0xFFFFull },
  { AML_DWORD_OP,              PST_V_INT,  0xFFFFFFFFull },
  { AML_QWORD_OP,              PST_V_INT,  0xFFFFFFFFFFFFFFFFull },
  { AML_STRING_OP,             PST_V_STR,  0 },
  /* psargs.c acpi_ps_get_next_namepath */
  { AML_INT_NAMEPATH_OP,       PST_V_STR,  0 },
  /* psargs.c acpi_ps_get_next_field */
  { AML_INT_NAMEDFIELD_OP,     PST_V_SIZE, 0 },
  { AML_INT_RESERVEDFIELD_OP,  PST_V_SIZE, 0 },
  { AML_INT_ACCESSFIELD_OP,    PST_V_INT,  0xFFFFull },
  { AML_INT_EXTACCESSFIELD_OP, PST_V_INT,  0xFFFFFFull },
  { AML_INT_BYTELIST_OP,       PST_V_SIZE, 0 },
  /* no operands in the grammar */
  { AML_ZERO_OP,               PST_V_NONE, 0 },
  { AML_ONE_OP,                PST_V_NONE, 0 },
  { AML_ONES_OP,               PST_V_NONE, 0 },
  { AML_LOCAL0,                PST_V_NONE, 0 },
  { AML_ARG0,                  PST_V_NONE, 0 },
  { AML_NOOP_OP,               PST_V_NONE, 0 },
  { AML_BREAK_OP,              PST_V_NONE, 0 },
  { AML_CONTINUE_OP,           PST_V_NONE, 0 },
  { AML_BREAKPOINT_OP,         PST_V_NONE, 0 },
  { AML_REVISION_OP,           PST_V_NONE, 0 },
  { AML_DEBUG_OP,              PST_V_NONE, 0 }
};
#define PST_N_LEAVES \
  ((int) (sizeof (pst_leaf_kinds) / sizeof (pst_leaf_kinds[0])))

/* What value.string / value.name of a leaf points at: characters, not an op. */
static char pst_string_storage[8] = "HEGL";

/* ---- ops ---- */

/* The size acpi_ps_alloc_op() (psutils.c:85-116) allocates for this opcode:
** named, deferred and bytelist ops come from the "Acpi-ParseExt" cache
** (struct acpi_parse_obj_named), every other op from "Acpi-Parse"
** (struct acpi_parse_obj_common); utalloc.c:86-98 has the two sizes. */
static size_t
pst_op_size (u16 opcode)
{
  const struct acpi_opcode_info *info = acpi_ps_get_opcode_info (opcode);

  if ((info->flags & (AML_DEFER | AML_NAMED)) || opcode == AML_INT_BYTELIST_OP)
    return sizeof (struct acpi_parse_obj_named);
  return sizeof (struct acpi_parse_obj_common);
}

/* calloc through a volatile pointer.  An op is used through a pointer to
** union acpi_parse_object while being allocated smaller than the union, as
** in the kernel; if the compiler could see the allocation size, UBSan's
** object-size check would flag every member access in this harness.  ASan
** still knows the real size at run time, which is what we want. */
static void *(*volatile pst_calloc) (size_t, size_t) = calloc;

/* A zeroed op, as acpi_os_acquire_object + acpi_ps_init_op leave it. */
static union acpi_parse_object *
pst_new_op (u16 opcode)
{
  size_t                    size = pst_op_size (opcode);
  union acpi_parse_object  *op = pst_calloc (1, size);

  if (op == NULL) {
    hegel_health_fail ("pst_new_op: out of memory");
    abort ();
  }
  op->common.descriptor_type = ACPI_DESC_TYPE_PARSER;
  op->common.aml_opcode = opcode;
  op->common.flags = (size == sizeof (struct acpi_parse_obj_common))
                     ? ACPI_PARSEOP_GENERIC : ACPI_PARSEOP_NAMED_OBJECT;
  return op;
}

static u16
pst_draw_container_opcode (hegel_testcase *tc)
{
  return pst_container_opcodes[hegel_draw_int (tc, 0, PST_N_CONTAINERS - 1)];
}

/* A leaf op with its value union filled as the parser fills it.  For
** integers the all-ones value is drawn on purpose half of the time: read as
** value.arg it is a wild pointer, so a missing "has args" check crashes. */
static union acpi_parse_object *
pst_draw_leaf_op (hegel_testcase *tc)
{
  const struct pst_leaf_kind *k =
    &pst_leaf_kinds[hegel_draw_int (tc, 0, PST_N_LEAVES - 1)];
  union acpi_parse_object    *op = pst_new_op (k->opcode);

  switch (k->kind) {
  case PST_V_INT:
    if (hegel_draw_bool (tc))
      op->common.value.integer = k->mask;
    else
      op->common.value.integer = hegel_draw_u64 (tc, 0, k->mask);
    break;
  case PST_V_SIZE:
    op->common.value.size = (u32) hegel_draw_u64 (tc, 1, 0xFFFFFFFFull);
    break;
  case PST_V_STR:
    op->common.value.string = pst_string_storage;
    break;
  case PST_V_NONE:
    break;
  }
  return op;
}

/* ---- a parse tree and its model ---- */

#define PST_MAX_NODES 40

struct pst_tree {
  int                       n;                    /* nodes; node 0 is the root */
  union acpi_parse_object  *op[PST_MAX_NODES];
  int                       is_container[PST_MAX_NODES];
  int                       parent[PST_MAX_NODES];    /* -1 for the root */
  int                       nchild[PST_MAX_NODES];
  int                       child[PST_MAX_NODES][PST_MAX_NODES]; /* list order */
  int                       pre[PST_MAX_NODES];   /* pre[k]: k-th node, depth first */
  int                       pos[PST_MAX_NODES];   /* pos[pre[k]] == k */
};

/* Depth-first, parent before children, children in list order: the plain
** recursive definition, on the model's arrays. */
static void
pst_preorder_from (const struct pst_tree *t, int node, int *out, int *count)
{
  int k;

  out[(*count)++] = node;
  for (k = 0; k < t->nchild[node]; k++)
    pst_preorder_from (t, t->child[node][k], out, count);
}

/* Draw a tree of 1..PST_MAX_NODES ops.  The root is a Scope (the parser's
** root, acpi_ps_create_scope_op) or a Method (the tree the debugger walks).
** Every other node hangs under an earlier container, either the newest one
** (deep trees) or any (bushy trees), and is linked with acpi_ps_append_arg,
** one op at a time, as psloop.c:123 does.  A container may stay childless
** (an empty Package, an If with no body). */
static struct pst_tree *
pst_draw_tree (hegel_testcase *tc)
{
  struct pst_tree *t = hegel_alloc (tc, sizeof (*t));
  int              cont[PST_MAX_NODES];
  int              ncont = 0;
  int              count = 0;
  int              i;

  t->n = hegel_draw_int (tc, 1, PST_MAX_NODES);
  t->op[0] = pst_new_op (hegel_draw_bool (tc) ? AML_METHOD_OP : AML_SCOPE_OP);
  t->is_container[0] = 1;
  t->parent[0] = -1;
  cont[ncont++] = 0;

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 1; i < t->n; i++) {
    int p;

    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (hegel_draw_bool (tc))
      p = cont[ncont - 1];
    else
      p = cont[hegel_draw_int (tc, 0, ncont - 1)];
    if (hegel_draw_bool (tc)) {
      t->op[i] = pst_new_op (pst_draw_container_opcode (tc));
      t->is_container[i] = 1;
      cont[ncont++] = i;
    } else {
      t->op[i] = pst_draw_leaf_op (tc);
    }
    hegel_stop_span (tc, 0);

    t->parent[i] = p;
    t->child[p][t->nchild[p]++] = i;
    acpi_ps_append_arg (t->op[p], t->op[i]);
  }
  hegel_stop_span (tc, 0);

  pst_preorder_from (t, 0, t->pre, &count);
  for (i = 0; i < t->n; i++)
    t->pos[t->pre[i]] = i;
  return t;
}

/* Index of an op in the tree; -1 for NULL, -2 for a pointer that is not
** one of the tree's ops. */
static int
pst_index_of (const struct pst_tree *t, const union acpi_parse_object *op)
{
  int i;

  if (op == NULL)
    return -1;
  for (i = 0; i < t->n; i++)
    if (t->op[i] == op)
      return i;
  return -2;
}

/* Is `node` below `anc` (and not `anc` itself)?  By the model's parents. */
static int
pst_is_strictly_below (const struct pst_tree *t, int node, int anc)
{
  int p;

  for (p = t->parent[node]; p >= 0; p = t->parent[p])
    if (p == anc)
      return 1;
  return 0;
}

/* The tree's shape for the failure report: "n=5 parents=-1,0,0,1,1
** opcodes=10,a0,a,..." (opcodes in hex). */
static void
pst_note_tree (hegel_testcase *tc, const struct pst_tree *t)
{
  char   buf[1024];
  size_t len = 0;
  int    i;

  len += (size_t) snprintf (buf + len, sizeof (buf) - len, "n=%d parents=", t->n);
  for (i = 0; i < t->n && len < sizeof (buf) - 16; i++)
    len += (size_t) snprintf (buf + len, sizeof (buf) - len, "%s%d",
                              i ? "," : "", t->parent[i]);
  if (len < sizeof (buf) - 16)
    len += (size_t) snprintf (buf + len, sizeof (buf) - len, " opcodes=");
  for (i = 0; i < t->n && len < sizeof (buf) - 16; i++)
    len += (size_t) snprintf (buf + len, sizeof (buf) - len, "%s%x",
                              i ? "," : "", (unsigned) t->op[i]->common.aml_opcode);
  hegel_note (tc, buf);
}

static void
pst_free_tree (struct pst_tree *t)
{
  int i;

  for (i = 0; i < t->n; i++)
    free (t->op[i]);
}

#endif /* PSTREE_COMMON_H */
