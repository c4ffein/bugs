/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* relocs (64-bit) robustness, table family: section headers intact, but a
** symbol's st_name / st_shndx, a relocation's symbol index (r_info), or a
** string table's last byte (no terminating NUL) is changed.  Property: die()
** or a normal return, never an invalid access.  Reading the code: st_name is
** never checked against the string table size, ELF_R_SYM(r_info) never
** against the symbol count, an SHN_XINDEX symbol without a SYMTAB_SHNDX
** table reads secs[0].xsymtab (NULL): expected red (trusted input). */
#include "relocs_64.c"
#include "relocs_robust.h"

static void mutate_table (hegel_testcase *tc, const struct rh_model *m, struct rh_image *im)
{
  char msg[96];
  int what = hegel_draw_int (tc, 0, 3);
  Elf_Sym *sym = (Elf_Sym *) (im->buf + im->symoff);
  int i = hegel_draw_int (tc, 1, m->nsyms);
  uint64_t v = hegel_draw_u64 (tc, 0, hegel_draw_int (tc, 0, 1) ? 300 : UINT32_MAX);
  switch (what) {
  case 0: sym[i].st_name = (Elf64_Word) v; break;
  case 1: sym[i].st_shndx = (Elf64_Section) (hegel_draw_int (tc, 0, 1) ? SHN_XINDEX : v); break;
  case 2: {
    int k = hegel_draw_int (tc, 0, m->nrs - 1);
    if (m->rs[k].n == 0) break;
    int j = hegel_draw_int (tc, 0, m->rs[k].n - 1);
    Elf_Rel *r = (Elf_Rel *) (im->buf + im->reloff[k]) + j;
    r->r_info = ELF64_R_INFO ((uint32_t) v, ELF64_R_TYPE (r->r_info));
    break;
  }
  default: {
    Elf_Shdr *st = rh_shdr (im, RH_SEC_STRTAB);
    if (st->sh_size) im->buf[st->sh_offset + st->sh_size - 1] = 'A';
    break;
  }
  }
  snprintf (msg, sizeof msg, "mutation %d on symbol %d value 0x%llx", what, i,
            (unsigned long long) v);
  hegel_note (tc, msg);
}

static void test_relocs64_robust_tables (hegel_testcase *tc)
{
  rh_robust (tc, mutate_table);
}

int main (void)
{
  hegel_run_test_n (test_relocs64_robust_tables, 1000);
  return 0;
}
