/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* relocs (64-bit): process_64 / emit_relocs / do_reloc64 against a model.
** On a well-formed x86-64 ELF drawn from relocs_harness.h's model (random
** symbols of known regex class and section, relocation sections applying to
** ALLOC, NOTE and non-ALLOC sections, offsets around the int32 limits,
** extended section numbering on or off), the tool:
**   - dies exactly when the model says so: an unsupported type on a defined
**     symbol, an absolute R_X86_64_{64,32,32S} on a symbol neither S_ABS- nor
**     S_REL-whitelisted, an offset that does not sign-extend from 32 bits, or
**     --realmode;
**   - otherwise emits 0, the sorted R_X86_64_64 offsets, 0, the sorted
**     R_X86_64_32/32S offsets, as u32 LE words or as ".long" text.
** Expected green. */
#include "relocs_64.c"
#include "relocs_check.h"

static void test_relocs64_emit (hegel_testcase *tc)
{
  struct rh_model *m = hegel_alloc (tc, sizeof *m);
  m->realmode = 0;
  m->ext_shnum = hegel_draw_int (tc, 0, 3) == 0;
  m->ext_shstrndx = hegel_draw_int (tc, 0, 3) == 0;
  rh_draw_syms (tc, m, 0);
  rh_draw_rels (tc, m, RH_MAX_RELSEC);
  int text = HEGEL_DRAW_BOOL ();
  int real = hegel_draw_int (tc, 0, 15) == 0;

  uint32_t *l64 = hegel_alloc (tc, RH_MAX_RELSEC * RH_MAX_RELS * 4);
  uint32_t *l32 = hegel_alloc (tc, RH_MAX_RELSEC * RH_MAX_RELS * 4);
  size_t n64 = 0, n32 = 0;
  bool want_die = real;
  for (int k = 0; k < m->nrs && !want_die; k++) {
    if (!rh_walked (&m->rs[k])) continue;
    for (int j = 0; j < m->rs[k].n && !want_die; j++) {
      const struct rh_rel *r = &m->rs[k].r[j];
      const struct rh_sym *s = &m->s[r->sym];
      if (s->raw_shndx == SHN_UNDEF) continue;
      switch (r->type) {
      case R_X86_64_NONE: case R_X86_64_PC32: case R_X86_64_PLT32: case 42: case R_X86_64_PC64:
        break;
      case R_X86_64_64: case R_X86_64_32: case R_X86_64_32S: {
        bool shn_abs = s->raw_shndx == SHN_ABS && !m_rel (m, s);
        if (shn_abs) {
          if (!m_abs (m, s)) want_die = true;
          break;
        }
        if ((int64_t) (int32_t) r->offset != (int64_t) r->offset) { want_die = true; break; }
        if (r->type == R_X86_64_64) l64[n64++] = (uint32_t) r->offset;
        else l32[n32++] = (uint32_t) r->offset;
        break;
      }
      default:
        want_die = true;
      }
    }
  }
  rh_note_model (tc, m);
  char msg[96];
  snprintf (msg, sizeof msg, "text %d realmode %d ext_shnum %d ext_shstrndx %d -> model die %d",
            text, real, m->ext_shnum, m->ext_shstrndx, want_die);
  hegel_note (tc, msg);

  struct rh_image im;
  rh_build (tc, m, &im);
  char *out;
  size_t outlen;
  int died = rh_run (tc, im.buf, im.len, real, text, 0, 0, 0, &out, &outlen);
  HEGEL_ASSERT (died == want_die, "relocs %s, model says %s (%s)", died ? "died" : "succeeded",
                want_die ? "die" : "succeed", rh_die_msg);
  if (!died) {
    uint32_t *lists[2] = { l64, l32 };
    size_t counts[2] = { n64, n32 };
    const long lead[2] = { 0, 0 };
    rh_check_output (tc, out, outlen, text, 2, lists, counts, lead);
  }
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_relocs64_emit, 1000);
  return 0;
}
