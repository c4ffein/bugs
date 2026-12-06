/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* vm_get_page_prot / protection_map (arch/loongarch/mm/cache.c) against
** the generic mmap protection semantics (mm/mmap.c's comment on
** protection_map: private writable mappings are copy-on-write).
**
** Property, for every vm_flags value (low four bits select the entry, the
** rest must be ignored):
**  - user PLV and coherent-cached on every entry;
**  - hardware-writable (_PAGE_WRITE) iff VM_SHARED and VM_WRITE;
**  - executable (no _PAGE_NO_EXEC) iff VM_EXEC;
**  - readable (no _PAGE_NO_READ) iff any of READ/WRITE/EXEC is set;
**  - an access-less entry is PROTNONE, not present nor valid; any other
**    entry is present and valid. */
#include "cache_common.h"

static void test_prot (hegel_testcase *tc)
{
  unsigned long low = (unsigned long) hegel_draw_int (tc, 0, 15);
  unsigned long high = hegel_draw_bool (tc) ? (hegel_draw_u64 (tc, 0, UINT64_MAX) & ~0xfUL) : 0;
  vm_flags_t f = low | high;
  unsigned long p = pgprot_val (vm_get_page_prot (f));
  bool r = f & VM_READ, w = f & VM_WRITE, x = f & VM_EXEC, s = f & VM_SHARED;

  char note[64];
  snprintf (note, sizeof note, "vm_flags=0x%lx prot=0x%lx", f, p);
  hegel_note (tc, note);

  HEGEL_ASSERT ((p & _PAGE_PLV) == _PAGE_USER, "not user PLV");
  HEGEL_ASSERT ((p & _CACHE_MASK) == _CACHE_CC, "not coherent cached");
  HEGEL_ASSERT (!!(p & _PAGE_WRITE) == (s && w), "_PAGE_WRITE=%d for shared=%d write=%d",
                !!(p & _PAGE_WRITE), s, w);
  HEGEL_ASSERT (!(p & _PAGE_NO_EXEC) == x, "exec=%d but NO_EXEC=%d", x, !!(p & _PAGE_NO_EXEC));
  HEGEL_ASSERT (!(p & _PAGE_NO_READ) == (r || w || x), "readable mismatch");
  if (!(r || w || x)) {
    HEGEL_ASSERT (p & _PAGE_PROTNONE, "no-access entry lacks PROTNONE");
    HEGEL_ASSERT (!(p & (_PAGE_PRESENT | _PAGE_VALID)), "no-access entry present/valid");
  } else {
    HEGEL_ASSERT ((p & (_PAGE_PRESENT | _PAGE_VALID)) == (_PAGE_PRESENT | _PAGE_VALID),
                  "accessible entry not present+valid");
    HEGEL_ASSERT (!(p & _PAGE_PROTNONE), "accessible entry has PROTNONE");
  }
  HEGEL_ASSERT (!(p & (_PAGE_DIRTY | _PAGE_MODIFIED | _PAGE_GLOBAL)),
                "entry pre-dirtied or global");
}

int main (void)
{
  hegel_run_test_n (test_prot, 300);
  return 0;
}
