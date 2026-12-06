/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared body of the test_relocs64_robust_* tests: draw a well-formed model
** ELF, apply 1..3 mutations of one family, run one of relocs' four modes.
** Property: the tool either dies (its die() is caught) or returns -- it
** never reads or writes out of bounds (ASan) or dereferences NULL.  relocs
** runs on the kernel's own vmlinux, so a red here is a robustness finding on
** trusted input, not a security bug. */
#ifndef RELOCS_ROBUST_H
#define RELOCS_ROBUST_H
#include "relocs_harness.h"

/* huge sh_size values must make malloc fail (-> die), not abort ASan */
const char *__asan_default_options (void)
{
  return "allocator_may_return_null=1";
}

typedef void (*rh_mutator) (hegel_testcase *tc, const struct rh_model *m, struct rh_image *im);

static void rh_robust (hegel_testcase *tc, rh_mutator mutate)
{
  struct rh_model *m = hegel_alloc (tc, sizeof *m);
  m->realmode = 0;
  m->ext_shnum = HEGEL_DRAW_BOOL ();
  m->ext_shstrndx = HEGEL_DRAW_BOOL ();
  m->xindex = HEGEL_DRAW_BOOL ();
  rh_draw_syms (tc, m, 1);
  rh_draw_rels (tc, m, RH_MAX_RELSEC);
  int mode = hegel_draw_int (tc, 0, 3);
  struct rh_image im;
  rh_build (tc, m, &im);
  int nmut = hegel_draw_int (tc, 1, 3);
  for (int i = 0; i < nmut; i++) mutate (tc, m, &im);
  char msg[64];
  snprintf (msg, sizeof msg, "mode %d (0 emit, 1 info, 2 abs-syms, 3 abs-relocs)", mode);
  hegel_note (tc, msg);
  char *out;
  size_t outlen;
  rh_run (tc, im.buf, im.len, 0, HEGEL_DRAW_BOOL (), mode == 2, mode == 3, mode == 1, &out,
          &outlen);
  free (out);
}

static Elf_Shdr *rh_shdr (struct rh_image *im, unsigned i)
{
  return (Elf_Shdr *) (im->buf + im->shoff) + i;
}

#endif
