/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* vdso2c robustness: a well-formed image with one header field changed --
** e_phoff, e_phnum, e_shoff, e_shnum, e_shstrndx, the PT_DYNAMIC offset or
** size, a section's sh_name, the symbol table's sh_link / sh_entsize /
** sh_size, or a symbol's st_name.  Property: the tool reaches fail() or
** returns; it never reads outside the image nor traps.  Reading the code
** nothing of this is bounds-checked (only extract() checks its section), and
** sh_entsize == 0 divides by zero: expected red.  vdso2c reads the vDSO the
** build just linked, so a red is a robustness finding on trusted input. */
#include "vdso2c_harness.h"

#define VD_PUT(p, w, v) do { if ((w) == 8) put_unaligned_le64 ((v), (p));            \
                             else if ((w) == 4) put_unaligned_le32 ((uint32_t) (v), (p)); \
                             else put_unaligned_le16 ((uint16_t) (v), (p)); } while (0)

static void test_vdso2c_robust (hegel_testcase *tc)
{
  struct vd_model *m = hegel_alloc (tc, sizeof *m);
  vd_draw (tc, m);
  if (!m->name) m->name = "vdso_image_64";
  struct vd_layout l;
  unsigned char *raw = vd_build (tc, m, &l);
  bool b64 = m->bits == 64;
  /* field offsets inside the ELF structures (ELF spec layout) */
  size_t ehsz_phoff = b64 ? 32 : 28, ehsz_shoff = b64 ? 40 : 32;
  size_t e_phnum = b64 ? 56 : 44, e_shnum = b64 ? 60 : 48, e_shstrndx = b64 ? 62 : 50;
  size_t phsz = b64 ? 56 : 32, shsz = b64 ? 64 : 40, symsz = b64 ? 24 : 16;
  int w = b64 ? 8 : 4;
  uint64_t v = HEGEL_DRAW_BOOL () ? hegel_draw_u64 (tc, 0, 4 * l.len)
                                  : hegel_draw_u64 (tc, 0, b64 ? UINT64_MAX : UINT32_MAX);
  int what = hegel_draw_int (tc, 0, 11);
  unsigned char *sym3 = raw + l.shoff + 3 * shsz;     /* the .symtab header */
  switch (what) {
  case 0: VD_PUT (raw + ehsz_phoff, w, v); break;
  case 1: VD_PUT (raw + e_phnum, 2, v); break;
  case 2: VD_PUT (raw + ehsz_shoff, w, v); break;
  case 3: VD_PUT (raw + e_shnum, 2, v); break;
  case 4: VD_PUT (raw + e_shstrndx, 2, v); break;
  case 5: VD_PUT (raw + l.phoff + phsz + (b64 ? 8 : 4), w, v); break;      /* PT_DYNAMIC p_offset */
  case 6: VD_PUT (raw + l.phoff + phsz + (b64 ? 40 : 20), w, v); break;    /* PT_DYNAMIC p_memsz */
  case 7: VD_PUT (raw + l.shoff + (size_t) hegel_draw_int (tc, 0, (int) l.shnum - 1) * shsz, 4, v);
          break;                                                            /* sh_name */
  case 8: VD_PUT (sym3 + (b64 ? 40 : 24), 4, v); break;                    /* sh_link */
  case 9: VD_PUT (sym3 + (b64 ? 56 : 36), w, hegel_draw_int (tc, 0, 3) == 0 ? 0 : v); break;
  case 10: VD_PUT (sym3 + (b64 ? 32 : 20), w, v); break;                   /* sh_size */
  default:
    if (m->nsym > 0)
      VD_PUT (raw + l.symoff + (size_t) hegel_draw_int (tc, 1, m->nsym) * symsz, 4, v);
  }
  char msg[96];
  snprintf (msg, sizeof msg, "ELF%d raw %zu: mutation %d value 0x%llx", m->bits, l.len, what,
            (unsigned long long) v);
  hegel_note (tc, msg);
  char *out;
  size_t outlen;
  vd_run (tc, m, raw, l.len, &out, &outlen);
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_vdso2c_robust, 1000);
  return 0;
}
