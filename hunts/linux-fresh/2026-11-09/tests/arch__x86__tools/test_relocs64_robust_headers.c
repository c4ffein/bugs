/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* relocs (64-bit) robustness, header family: mutate e_shoff / e_shnum /
** e_shstrndx, or a section header's sh_type, sh_link, sh_info, sh_name,
** sh_offset, sh_size (and the extended-numbering words in section 0), then
** run the tool.  Property: die() or a normal return, never an invalid
** access.  Reading the code, nothing bounds sh_info (&secs[sh_info]),
** sh_link >= shnum leaves sec->link NULL and walk_relocs dereferences it,
** sh_name is used unchecked against the section-name table, which itself
** need not be a STRTAB (NULL strtab): expected red (trusted input). */
#include "relocs_64.c"
#include "relocs_robust.h"

static void mutate_header (hegel_testcase *tc, const struct rh_model *m, struct rh_image *im)
{
  Elf_Ehdr *eh = (Elf_Ehdr *) im->buf;
  unsigned shnum = rh_shnum (m);
  unsigned i = (unsigned) hegel_draw_int (tc, 0, (int) shnum - 1);
  Elf_Shdr *sh = rh_shdr (im, i);
  char msg[96];
  int what = hegel_draw_int (tc, 0, 9);
  uint64_t v = hegel_draw_int (tc, 0, 1) ? hegel_draw_u64 (tc, 0, 64)
                                         : hegel_draw_u64 (tc, 0, UINT64_MAX);
  switch (what) {
  case 0: eh->e_shoff = v; break;
  case 1: eh->e_shnum = (Elf64_Half) v; break;
  case 2: eh->e_shstrndx = (Elf64_Half) v; break;
  case 3: sh->sh_type = (Elf64_Word) hegel_draw_int (tc, 0, 20); break;
  case 4: sh->sh_link = (Elf64_Word) v; break;
  case 5: sh->sh_info = (Elf64_Word) v; break;
  case 6: sh->sh_name = (Elf64_Word) v; break;
  case 7: sh->sh_offset = v; break;
  case 8: sh->sh_size = v; break;
  default: rh_shdr (im, 0)->sh_size = v; rh_shdr (im, 0)->sh_link = (Elf64_Word) v; break;
  }
  snprintf (msg, sizeof msg, "mutation %d on section %u value 0x%llx", what, i,
            (unsigned long long) v);
  hegel_note (tc, msg);
}

static void test_relocs64_robust_headers (hegel_testcase *tc)
{
  rh_robust (tc, mutate_header);
}

int main (void)
{
  hegel_run_test_n (test_relocs64_robust_headers, 1000);
  return 0;
}
