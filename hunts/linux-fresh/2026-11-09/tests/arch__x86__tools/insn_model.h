/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A small, conservative x86 encoding model: a generator of instructions
** whose length (and field sizes) we know from the SDM, independently of
** the kernel's decoder.  Only plain encodings are produced:
**   - legacy prefixes 66 / 67 / one segment prefix (26 2e 36 3e 64 65),
**     each at most once, in any order, never on branches;
**   - a REX prefix (40..4f) in 64-bit mode only, right before the opcode;
**   - opcodes 90, c3, 01/03/89/8b /r, 05 Iz, 81 /r Iz, 83 /r Ib, c7 /0 Iz,
**     b8+r Iv, e8/e9 rel32, eb rel8, 0f 1f /0, 0f af /r, 0f 84 rel32;
**   - ModRM / SIB / displacement by the 32-bit rules (also 64-bit mode,
**     with or without 67), or the 16-bit rules (67 in 32-bit mode).
** No lock, no f2/f3, no VEX/EVEX/REX2, no 66 on near branches.
** Needs only hegel_c.h; include it after the decoder. */
#ifndef INSN_MODEL_H
#define INSN_MODEL_H

#include <string.h>
#include <stdio.h>
#include "hegel_c.h"

enum insn_model_kind {
  IM_NOP, IM_RET, IM_ALU_RM, IM_ADD_EAX_IZ, IM_GRP1_IZ, IM_GRP1_IB, IM_MOV_RM_IZ,
  IM_MOV_R_IV, IM_CALL, IM_JMP, IM_JMP_SHORT, IM_NOPL, IM_IMUL, IM_JE, IM_NKINDS
};

struct insn_model {
  unsigned char bytes[16];
  int len;
  int kind;
  int npfx;        /* legacy prefix bytes */
  int nrex;        /* 0 or 1 */
  int nopc;        /* opcode bytes */
  int nmodrm;      /* 0 or 1 */
  int nsib;        /* 0 or 1 */
  int ndisp;       /* 0, 1, 2 or 4 */
  int nimm;        /* 0, 1, 2, 4 or 8 */
  int disp;        /* displacement, sign-extended */
  long long imm;   /* immediate, sign-extended from nimm bytes */
};

static void im_put (struct insn_model *m, unsigned char b)
{
  m->bytes[m->len++] = b;
}

/* Draws n little-endian bytes, appends them, returns them sign-extended. */
static long long im_put_le (hegel_testcase *tc, struct insn_model *m, int n)
{
  unsigned long long v = 0;
  int i;

  for (i = 0; i < n; i++) {
    unsigned char b = (unsigned char) hegel_draw_int (tc, 0, 255);
    im_put (m, b);
    v |= (unsigned long long) b << (8 * i);
  }
  if (n == 1)
    return (signed char) v;
  if (n == 2)
    return (short) v;
  if (n == 4)
    return (int) v;
  return (long long) v;
}

/* ModRM (+ SIB + displacement).  fixed_reg < 0: any reg field. */
static void im_modrm (hegel_testcase *tc, struct insn_model *m, int addr16, int fixed_reg)
{
  int mod = hegel_draw_int (tc, 0, 3);
  int reg = fixed_reg >= 0 ? fixed_reg : hegel_draw_int (tc, 0, 7);
  int rm = hegel_draw_int (tc, 0, 7);
  int nd = 0;

  im_put (m, (unsigned char) ((mod << 6) | (reg << 3) | rm));
  m->nmodrm = 1;
  if (mod == 3)
    return;
  if (addr16) {
    if (mod == 1)
      nd = 1;
    else if (mod == 2 || (mod == 0 && rm == 6))
      nd = 2;
  } else {
    int base = -1;
    if (rm == 4) {
      int sib = hegel_draw_int (tc, 0, 255);
      im_put (m, (unsigned char) sib);
      m->nsib = 1;
      base = sib & 7;
    }
    if (mod == 1)
      nd = 1;
    else if (mod == 2 || (mod == 0 && rm == 5) || (mod == 0 && base == 5))
      nd = 4;
  }
  m->ndisp = nd;
  if (nd)
    m->disp = (int) im_put_le (tc, m, nd);
}

static void insn_model_draw (hegel_testcase *tc, int x86_64, struct insn_model *m)
{
  static const unsigned char segs[6] = { 0x26, 0x2e, 0x36, 0x3e, 0x64, 0x65 };
  static const unsigned char alu[4] = { 0x01, 0x03, 0x89, 0x8b };
  int has66 = 0, has67 = 0, rexw = 0, opsize16, addr16, branch;

  memset (m, 0, sizeof *m);
  m->kind = hegel_draw_int (tc, 0, IM_NKINDS - 1);
  branch = m->kind == IM_CALL || m->kind == IM_JMP || m->kind == IM_JMP_SHORT
           || m->kind == IM_JE;

  if (!branch) {
    unsigned char pf[3];
    int np = 0, i;

    if (HEGEL_DRAW_BOOL ()) {
      pf[np++] = 0x66;
      has66 = 1;
    }
    if (HEGEL_DRAW_BOOL ()) {
      pf[np++] = 0x67;
      has67 = 1;
    }
    if (HEGEL_DRAW_BOOL ())
      pf[np++] = segs[hegel_draw_int (tc, 0, 5)];
    for (i = np - 1; i > 0; i--) {
      int j = hegel_draw_int (tc, 0, i);
      unsigned char t = pf[i];
      pf[i] = pf[j];
      pf[j] = t;
    }
    for (i = 0; i < np; i++)
      im_put (m, pf[i]);
    m->npfx = np;
    if (x86_64 && HEGEL_DRAW_BOOL ()) {
      unsigned char rex = (unsigned char) (0x40 | hegel_draw_int (tc, 0, 15));
      im_put (m, rex);
      m->nrex = 1;
      rexw = (rex & 8) != 0;
    }
  }
  opsize16 = has66 && !rexw;
  addr16 = !x86_64 && has67;

  switch (m->kind) {
  case IM_NOP:
    im_put (m, 0x90);
    m->nopc = 1;
    break;
  case IM_RET:
    im_put (m, 0xc3);
    m->nopc = 1;
    break;
  case IM_ALU_RM:
    im_put (m, alu[hegel_draw_int (tc, 0, 3)]);
    m->nopc = 1;
    im_modrm (tc, m, addr16, -1);
    break;
  case IM_ADD_EAX_IZ:
    im_put (m, 0x05);
    m->nopc = 1;
    m->nimm = opsize16 ? 2 : 4;
    break;
  case IM_GRP1_IZ:
    im_put (m, 0x81);
    m->nopc = 1;
    im_modrm (tc, m, addr16, -1);
    m->nimm = opsize16 ? 2 : 4;
    break;
  case IM_GRP1_IB:
    im_put (m, 0x83);
    m->nopc = 1;
    im_modrm (tc, m, addr16, -1);
    m->nimm = 1;
    break;
  case IM_MOV_RM_IZ:
    im_put (m, 0xc7);
    m->nopc = 1;
    im_modrm (tc, m, addr16, 0);
    m->nimm = opsize16 ? 2 : 4;
    break;
  case IM_MOV_R_IV:
    im_put (m, (unsigned char) (0xb8 + hegel_draw_int (tc, 0, 7)));
    m->nopc = 1;
    m->nimm = rexw ? 8 : opsize16 ? 2 : 4;
    break;
  case IM_CALL:
    im_put (m, 0xe8);
    m->nopc = 1;
    m->nimm = 4;
    break;
  case IM_JMP:
    im_put (m, 0xe9);
    m->nopc = 1;
    m->nimm = 4;
    break;
  case IM_JMP_SHORT:
    im_put (m, 0xeb);
    m->nopc = 1;
    m->nimm = 1;
    break;
  case IM_NOPL:
    im_put (m, 0x0f);
    im_put (m, 0x1f);
    m->nopc = 2;
    im_modrm (tc, m, addr16, 0);
    break;
  case IM_IMUL:
    im_put (m, 0x0f);
    im_put (m, 0xaf);
    m->nopc = 2;
    im_modrm (tc, m, addr16, -1);
    break;
  default: /* IM_JE */
    im_put (m, 0x0f);
    im_put (m, 0x84);
    m->nopc = 2;
    m->nimm = 4;
    break;
  }
  if (m->nimm)
    m->imm = im_put_le (tc, m, m->nimm);
}

/* "xx xx xx" into out (cap >= 3 * len + 1). */
static void insn_model_hex (const unsigned char *b, int len, char *out, size_t cap)
{
  size_t pos = 0;
  int i;

  out[0] = '\0';
  for (i = 0; i < len && pos + 4 <= cap; i++)
    pos += (size_t) snprintf (out + pos, cap - pos, i ? " %02x" : "%02x", b[i]);
}

#endif
