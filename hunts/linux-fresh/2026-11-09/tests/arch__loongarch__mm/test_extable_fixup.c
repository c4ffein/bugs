/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fixup_exception (arch/loongarch/mm/extable.c) against a model of the
** relative exception table (asm/extable.h, asm/asm-extable.h).
**
** A table of 1..8 entries with distinct instruction addresses, relative
** fixup offsets, a type in EX_TYPE_FIXUP / UACCESS_ERR_ZERO / BPF (BPF JIT
** off, so its handler declines) and any 10-bit data word (err register in
** bits 4:0, zero register in bits 9:5).  The faulting era either hits one
** entry or none.
**
** Properties:
**  - no entry for the era: returns false, regs untouched;
**  - FIXUP: returns true, csr_era = &ex->fixup + ex->fixup, nothing else
**    changes;
**  - UACCESS_ERR_ZERO: as FIXUP, plus regs[err] = -EFAULT and
**    regs[zero] = 0 (zero wins when they name the same register); $r0 is
**    never written; no other pt_regs field changes;
**  - BPF (no JIT): returns false, regs untouched. */
#include "prelude_extable.h"
#include "arch/loongarch/mm/extable.c"

static struct exception_table_entry *tbl;
static int tbl_n;

const struct exception_table_entry *search_exception_tables (unsigned long addr)
{
  for (int i = 0; i < tbl_n; i++)
    if ((unsigned long) &tbl[i].insn + tbl[i].insn == addr)
      return &tbl[i];
  return NULL;
}

static void test_fixup (hegel_testcase *tc)
{
  tbl_n = hegel_draw_int (tc, 1, 8);
  tbl = hegel_alloc (tc, tbl_n * sizeof *tbl);
  unsigned long base = (unsigned long) tbl;
  unsigned long insn_addr[8];
  for (int i = 0; i < tbl_n; i++) {
    insn_addr[i] = base + 4UL * (unsigned long) (i * 1000 + hegel_draw_int (tc, 0, 999));
    tbl[i].insn = (int) (long) (insn_addr[i] - (unsigned long) &tbl[i].insn);
    tbl[i].fixup = hegel_draw_int (tc, -(1 << 20), 1 << 20);
    tbl[i].type = (short) hegel_draw_int (tc, EX_TYPE_FIXUP, EX_TYPE_BPF);
    tbl[i].data = (short) hegel_draw_int (tc, 0, (1 << 10) - 1);
  }

  struct pt_regs *regs = hegel_alloc (tc, sizeof *regs);
  for (int i = 0; i < 32; i++)
    regs->regs[i] = hegel_draw_u64 (tc, 0, UINT64_MAX);
  regs->orig_a0 = 0x1111;
  regs->csr_badvaddr = 0x2222;
  regs->csr_crmd = 0x3333;
  regs->csr_prmd = 0x4444;
  regs->csr_euen = 0x5555;
  regs->csr_ecfg = 0x6666;
  regs->csr_estat = 0x7777;
  int hit = hegel_draw_int (tc, -1, tbl_n - 1);
  regs->csr_era = hit >= 0 ? insn_addr[hit] : base + 4UL * 9000 + 2;  /* no entry there */

  struct pt_regs before = *regs;
  char note[96];
  if (hit >= 0)
    snprintf (note, sizeof note, "hit entry %d type=%d data=0x%x", hit, tbl[hit].type,
              tbl[hit].data);
  else
    snprintf (note, sizeof note, "no entry");
  hegel_note (tc, note);

  bool ret = fixup_exception (regs);

  struct pt_regs want = before;
  bool want_ret = false;
  if (hit >= 0 && tbl[hit].type != EX_TYPE_BPF) {
    want_ret = true;
    want.csr_era = (unsigned long) &tbl[hit].fixup + tbl[hit].fixup;
    if (tbl[hit].type == EX_TYPE_UACCESS_ERR_ZERO) {
      int err = tbl[hit].data & 0x1f, zero = (tbl[hit].data >> 5) & 0x1f;
      if (err)
        want.regs[err] = (unsigned long) -EFAULT;
      if (zero)
        want.regs[zero] = 0;
    }
  }

  HEGEL_ASSERT (ret == want_ret, "fixup_exception returned %d, expected %d", ret, want_ret);
  HEGEL_ASSERT (regs->csr_era == want.csr_era, "csr_era 0x%lx, expected 0x%lx", regs->csr_era,
                want.csr_era);
  HEGEL_ASSERT (regs->regs[0] == before.regs[0], "$r0 written");
  for (int i = 1; i < 32; i++)
    HEGEL_ASSERT (regs->regs[i] == want.regs[i], "regs[%d]=0x%lx, expected 0x%lx", i,
                  regs->regs[i], want.regs[i]);
  HEGEL_ASSERT (regs->orig_a0 == want.orig_a0 && regs->csr_badvaddr == want.csr_badvaddr &&
                regs->csr_crmd == want.csr_crmd && regs->csr_prmd == want.csr_prmd &&
                regs->csr_euen == want.csr_euen && regs->csr_ecfg == want.csr_ecfg &&
                regs->csr_estat == want.csr_estat, "a CSR field of pt_regs changed");
}

int main (void)
{
  hegel_run_test_n (test_fixup, 1000);
  return 0;
}
