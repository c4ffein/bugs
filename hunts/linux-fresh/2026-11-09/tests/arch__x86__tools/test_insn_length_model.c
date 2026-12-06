/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (differential, insn_decode vs an encoding model): for every
** instruction drawn from insn_model.h (legacy 66/67/segment prefixes,
** REX in 64-bit mode, ModRM/SIB/disp by the 32- or 16-bit rules, imm8/16/
** 32/64, rel8/rel32), in the mode it was drawn for, insn_decode on a
** 15-byte buffer (instruction + random trailing bytes) returns 0 and
**   - length == the model's length,
**   - prefixes / REX / opcode / ModRM / SIB / displacement / immediate byte
**     counts == the model's,
**   - displacement.value == the model's sign-extended displacement,
**   - the immediate value (immediate1, plus immediate2 as the high half
**     for imm64) == the model's.
** The model stays on encodings whose length the SDM fixes beyond doubt, so
** a red points at the decoder or its generated tables.
** Expected: green. */
#include "hegel_c.h"

#define main insn_sanity_main
#include <insn_sanity.c>
#undef main

#include "insn_model.h"

static void test_length_model (hegel_testcase *tc)
{
  struct insn_model m;
  struct insn insn;
  unsigned char buf[MAX_INSN_SIZE];
  char note[160], hex[64];
  int mode64 = HEGEL_DRAW_BOOL ();
  int i, ret, nimm;
  long long imm;

  insn_model_draw (tc, mode64, &m);
  memcpy (buf, m.bytes, (size_t) m.len);
  for (i = m.len; i < MAX_INSN_SIZE; i++)
    buf[i] = (unsigned char) hegel_draw_int (tc, 0, 255);

  insn_model_hex (m.bytes, m.len, hex, sizeof hex);
  snprintf (note, sizeof note, "mode %d kind %d model len %d: %s", mode64 ? 64 : 32, m.kind,
            m.len, hex);
  hegel_note (tc, note);

  ret = insn_decode (&insn, buf, MAX_INSN_SIZE, mode64 ? INSN_MODE_64 : INSN_MODE_32);
  HEGEL_ASSERT (ret == 0, "decode failed (%d) on a valid instruction", ret);
  HEGEL_ASSERT (insn.length == m.len, "length %d, model says %d", insn.length, m.len);
  HEGEL_ASSERT (insn.prefixes.nbytes == m.npfx, "prefix bytes %d, model %d",
                insn.prefixes.nbytes, m.npfx);
  HEGEL_ASSERT (insn.rex_prefix.nbytes == m.nrex, "rex bytes %d, model %d",
                insn.rex_prefix.nbytes, m.nrex);
  HEGEL_ASSERT (insn.opcode.nbytes == m.nopc, "opcode bytes %d, model %d",
                insn.opcode.nbytes, m.nopc);
  HEGEL_ASSERT (insn.modrm.nbytes == m.nmodrm, "modrm bytes %d, model %d",
                insn.modrm.nbytes, m.nmodrm);
  HEGEL_ASSERT (insn.sib.nbytes == m.nsib, "sib bytes %d, model %d", insn.sib.nbytes, m.nsib);
  HEGEL_ASSERT (insn.displacement.nbytes == m.ndisp, "disp bytes %d, model %d",
                insn.displacement.nbytes, m.ndisp);
  if (m.ndisp)
    HEGEL_ASSERT (insn.displacement.value == m.disp, "disp value %d, model %d",
                  insn.displacement.value, m.disp);

  nimm = insn.immediate1.nbytes + insn.immediate2.nbytes;
  HEGEL_ASSERT (nimm == m.nimm, "immediate bytes %d (+%d), model %d",
                insn.immediate1.nbytes, insn.immediate2.nbytes, m.nimm);
  if (m.nimm == 8)
    imm = (long long) (((unsigned long long) (unsigned int) insn.immediate2.value << 32)
                       | (unsigned int) insn.immediate1.value);
  else
    imm = insn.immediate1.value;
  if (m.nimm)
    HEGEL_ASSERT (imm == m.imm, "immediate 0x%llx, model 0x%llx", (unsigned long long) imm,
                  (unsigned long long) m.imm);
}

int main (void)
{
  hegel_run_test_n (test_length_model, 2000);
  return 0;
}
