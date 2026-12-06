/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* relocs (32-bit): process_32 / emit_relocs / do_reloc32 / do_reloc_real
** against a model, on a well-formed i386 ELF from relocs_harness.h.
**   default mode: PC-relative and NONE types ignored; R_386_32 on a
**     non-absolute (or S_REL-whitelisted absolute) symbol is relocated, on an
**     S_ABS-whitelisted absolute one skipped, any other absolute one fatal;
**     any other type fatal.  Output: 0, sorted R_386_32 offsets.
**   --realmode (pa_ = S_REL = S_LIN, real_mode_seg = S_SEG, no S_ABS):
**     R_386_16 absolute+S_SEG -> 16-bit list, absolute otherwise fatal,
**     relative+S_LIN fatal, relative otherwise ignored; R_386_32 absolute
**     fatal (S_REL names are never "absolute" by construction), relative +
**     S_LIN relocated, otherwise ignored.  Output: count16, sorted 16-bit
**     list, count32, sorted 32-bit list.
** u32 LE or ".long" text.  Expected green. */
#include "relocs_32.c"
#include "relocs_check.h"

static void test_relocs32_emit (hegel_testcase *tc)
{
  struct rh_model *m = hegel_alloc (tc, sizeof *m);
  int real = HEGEL_DRAW_BOOL ();
  m->realmode = real;
  m->ext_shnum = hegel_draw_int (tc, 0, 3) == 0;
  m->ext_shstrndx = hegel_draw_int (tc, 0, 3) == 0;
  rh_draw_syms (tc, m, 0);
  rh_draw_rels (tc, m, RH_MAX_RELSEC);
  int text = HEGEL_DRAW_BOOL ();

  uint32_t *l16 = hegel_alloc (tc, RH_MAX_RELSEC * RH_MAX_RELS * 4);
  uint32_t *l32 = hegel_alloc (tc, RH_MAX_RELSEC * RH_MAX_RELS * 4);
  size_t n16 = 0, n32 = 0;
  bool want_die = false;
  for (int k = 0; k < m->nrs && !want_die; k++) {
    if (!rh_walked (&m->rs[k])) continue;
    for (int j = 0; j < m->rs[k].n && !want_die; j++) {
      const struct rh_rel *r = &m->rs[k].r[j];
      const struct rh_sym *s = &m->s[r->sym];
      bool shn_abs = s->raw_shndx == SHN_ABS && !m_rel (m, s);
      switch (r->type) {
      case R_386_NONE: case R_386_PC32: case R_386_PC16: case R_386_PC8: case R_386_PLT32:
        break;
      case R_386_16:
        if (!real) { want_die = true; break; }
        if (shn_abs) {
          if (m_abs (m, s)) break;
          if (m_seg (m, s)) { l16[n16++] = r->offset; break; }
          want_die = true;
        } else if (m_lin (m, s)) {
          want_die = true;
        }
        break;
      case R_386_32:
        if (shn_abs) {
          if (m_abs (m, s)) break;
          if (real && m_rel (m, s)) { l32[n32++] = r->offset; break; }
          if (real) { want_die = true; break; }
          want_die = true;
          break;
        }
        if (!real || m_lin (m, s)) l32[n32++] = r->offset;
        break;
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
    if (real) {
      uint32_t *lists[2] = { l16, l32 };
      size_t counts[2] = { n16, n32 };
      const long lead[2] = { -1, -1 };
      rh_check_output (tc, out, outlen, text, 2, lists, counts, lead);
    } else {
      uint32_t *lists[1] = { l32 };
      size_t counts[1] = { n32 };
      const long lead[1] = { 0 };
      rh_check_output (tc, out, outlen, text, 1, lists, counts, lead);
    }
  }
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_relocs32_emit, 1000);
  return 0;
}
