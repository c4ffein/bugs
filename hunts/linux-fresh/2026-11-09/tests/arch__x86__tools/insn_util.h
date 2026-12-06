/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Helpers for the decoder tests: a byte-stream generator biased toward
** the bytes the decoder branches on, and a field-by-field comparison of
** two decoded struct insn.  Include after the decoder (insn_sanity.c or
** insn_decoder_test.c), which defines struct insn. */
#ifndef INSN_UTIL_H
#define INSN_UTIL_H

#include <string.h>
#include <stdio.h>
#include "hegel_c.h"

/* Prefixes, escapes, REX/REX2/VEX/EVEX/XOP leaders, the emulate-prefix
** bytes, moffset / imm64 / far-pointer / enter opcodes, groups. */
static const unsigned char insn_interesting[] = {
  0x0f, 0x38, 0x3a, 0x66, 0x67, 0xf0, 0xf2, 0xf3, 0x26, 0x2e, 0x36, 0x3e,
  0x64, 0x65, 0x40, 0x41, 0x48, 0x4f, 0xc4, 0xc5, 0x62, 0x8f, 0xd5, 0x0b,
  0x78, 0x65, 0x6e, 0x6b, 0x76, 0x6d, 0xa0, 0xa1, 0xa2, 0xa3, 0xb8, 0xc7,
  0xf6, 0xf7, 0x9a, 0xea, 0xc8, 0x04, 0x05, 0x44, 0x84, 0x80, 0xff, 0x00,
  0xc0, 0x25, 0x24, 0x0c, 0x1f
};

static const unsigned char insn_xen_prefix[5] = { 0x0f, 0x0b, 0x78, 0x65, 0x6e };
static const unsigned char insn_kvm_prefix[5] = { 0x0f, 0x0b, 0x6b, 0x76, 0x6d };

/* Fills buf[0..n-1]: each byte either uniform or from the list above;
** sometimes starts with an emulate prefix. */
static void insn_draw_buf (hegel_testcase *tc, unsigned char *buf, int n)
{
  int i;
  int nint = (int) sizeof insn_interesting;

  for (i = 0; i < n; i++) {
    if (HEGEL_DRAW_BOOL ())
      buf[i] = insn_interesting[hegel_draw_int (tc, 0, nint - 1)];
    else
      buf[i] = (unsigned char) hegel_draw_int (tc, 0, 255);
  }
  if (n >= 5) {
    int e = hegel_draw_int (tc, 0, 7);
    if (e == 1)
      memcpy (buf, insn_xen_prefix, 5);
    else if (e == 2)
      memcpy (buf, insn_kvm_prefix, 5);
  }
}

static void insn_hex (const unsigned char *b, int len, char *out, size_t cap)
{
  size_t pos = 0;
  int i;

  out[0] = '\0';
  for (i = 0; i < len && pos + 4 <= cap; i++)
    pos += (size_t) snprintf (out + pos, cap - pos, i ? " %02x" : "%02x", b[i]);
}

static int insn_field_eq (const struct insn_field *a, const struct insn_field *b)
{
  return a->value == b->value && a->got == b->got && a->nbytes == b->nbytes;
}

/* Every decoded field except the buffer pointers.  If with_prefixes is
** 0, prefixes and length are left out (the caller checks them). */
static const char *insn_diff (const struct insn *a, const struct insn *b, int with_prefixes)
{
  if (with_prefixes && !insn_field_eq (&a->prefixes, &b->prefixes))
    return "prefixes";
  if (!insn_field_eq (&a->rex_prefix, &b->rex_prefix))
    return "rex_prefix";
  if (!insn_field_eq (&a->vex_prefix, &b->vex_prefix))
    return "vex_prefix";
  if (!insn_field_eq (&a->opcode, &b->opcode))
    return "opcode";
  if (!insn_field_eq (&a->modrm, &b->modrm))
    return "modrm";
  if (!insn_field_eq (&a->sib, &b->sib))
    return "sib";
  if (!insn_field_eq (&a->displacement, &b->displacement))
    return "displacement";
  if (!insn_field_eq (&a->immediate1, &b->immediate1))
    return "immediate1";
  if (!insn_field_eq (&a->immediate2, &b->immediate2))
    return "immediate2";
  if (a->emulate_prefix_size != b->emulate_prefix_size)
    return "emulate_prefix_size";
  if (a->attr != b->attr)
    return "attr";
  if (a->opnd_bytes != b->opnd_bytes)
    return "opnd_bytes";
  if (a->addr_bytes != b->addr_bytes)
    return "addr_bytes";
  if (with_prefixes && a->length != b->length)
    return "length";
  if (a->x86_64 != b->x86_64)
    return "x86_64";
  return NULL;
}

#endif
