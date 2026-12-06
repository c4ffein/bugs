/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* vdso2c rejections: a well-formed image with exactly one defect -- not
** ET_DYN, no PT_LOAD, two PT_LOADs, PT_LOAD not at offset 0, memsz !=
** filesz, a stripped image shorter than the load size, no PT_DYNAMIC, a
** relocation tag (DT_TEXTREL) before DT_NULL, no SHT_SYMTAB, a required
** symbol defined twice with nonzero values -- reaches fail() and writes
** nothing.  Expected green. */
#include "vdso2c_harness.h"

static void test_vdso2c_reject (hegel_testcase *tc)
{
  struct vd_model *m = hegel_alloc (tc, sizeof *m);
  vd_draw (tc, m);
  m->defect = hegel_draw_int (tc, 1, VD_NDEFECTS - 1);
  if (m->defect == VD_SHORT_STRIPPED) {
    m->load = m->slen + (size_t) hegel_draw_int (tc, 1, 4096);
  }
  if (m->defect == VD_DUP_SYM) {
    if (m->nsym == 0) m->nsym = 1;
    m->s[1].req = hegel_draw_int (tc, 0, VD_NREQ - 1);
    for (int i = 2; i <= m->nsym; i++)
      if (m->s[i].req == m->s[1].req) m->s[i].req = -1;
    if (m->s[1].value == 0) m->s[1].value = 1;
  }
  char msg[64];
  snprintf (msg, sizeof msg, "ELF%d defect %d", m->bits, m->defect);
  hegel_note (tc, msg);
  struct vd_layout l;
  unsigned char *raw = vd_build (tc, m, &l);
  char *out;
  size_t outlen;
  int failed = vd_run (tc, m, raw, l.len, &out, &outlen);
  HEGEL_ASSERT (failed, "defect %d not rejected", m->defect);
  HEGEL_ASSERT (outlen == 0, "defect %d: %zu bytes written before failing", m->defect, outlen);
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_vdso2c_reject, 500);
  return 0;
}
