/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* vdso2c duplicate detection when the first definition's value is 0: a
** required symbol defined twice must be rejected (fail("duplicate symbol"))
** whatever its values.  The tool marks "seen" by a nonzero syms[k], so a
** first definition at value 0 is silently overwritten by the second.
** Expected red?: in a real vDSO a symbol at offset 0 would sit on the ELF
** header, so this is a latent check gap rather than a reachable bug. */
#include "vdso2c_harness.h"

static void test_vdso2c_dup_zero (hegel_testcase *tc)
{
  struct vd_model *m = hegel_alloc (tc, sizeof *m);
  vd_draw (tc, m);
  m->defect = VD_DUP_SYM;
  if (m->nsym == 0) m->nsym = 1;
  m->s[1].req = hegel_draw_int (tc, 0, VD_NREQ - 1);
  for (int i = 2; i <= m->nsym; i++)
    if (m->s[i].req == m->s[1].req) m->s[i].req = -1;
  m->s[1].value = 0;
  char msg[96];
  snprintf (msg, sizeof msg, "ELF%d: %s defined at 0 then at 0x40", m->bits,
            required_syms[m->s[1].req].name);
  hegel_note (tc, msg);
  struct vd_layout l;
  unsigned char *raw = vd_build (tc, m, &l);
  char *out;
  size_t outlen;
  int failed = vd_run (tc, m, raw, l.len, &out, &outlen);
  HEGEL_ASSERT (failed, "duplicate %s (first at 0) accepted", required_syms[m->s[1].req].name);
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_vdso2c_dup_zero, 100);
  return 0;
}
