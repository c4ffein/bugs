/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model test: vdma_alloc / vdma_free / vdma_log2phys / vdma_phys2log
** (arch/mips/jazz/jazzdma.c) against a list of live allocations.
**
** Properties, after every operation:
**   - vdma_alloc is first-fit: it returns the lowest run of free entries
**     that holds its page count, or DMA_MAPPING_ERROR when there is none;
**     invalid arguments (paddr > 0x1fffffff, size 0 or > 4 MB) fail and
**     leave the table untouched;
**   - the returned logical address keeps the in-page offset of paddr and
**     vdma_log2phys (laddr + k) == paddr + k for every k < size;
**   - vdma_phys2log of an allocated physical address round-trips;
**   - vdma_free of a live mapping frees exactly its entries; vdma_free of
**     an address that does not start a mapping returns -1 and changes
**     nothing;
**   - the table never holds an owned entry outside a live mapping.
**
** Uses the padded table so one-past-the-end reads (test_vdma_table_end_oob)
** don't mask the logic; the page count is the kernel's own formula (the
** over-count is test_vdma_pages_tight's subject). */

#include "jazz_harness.h"

#define MAX_LIVE 64

typedef struct {
  unsigned long laddr, paddr, size;
  int first, pages;
} live_t;

typedef struct {
  live_t a[MAX_LIVE];
  int n;
} sm_t;

static void * sm_setup (void)
{
  h_init_padded ();
  return calloc (1, sizeof (sm_t));
}

static void sm_teardown (void * s)
{
  free (s);
  h_fini ();
}

static void snapshot (unsigned int * owner, unsigned int * frame)
{
  for (int i = 0; i < H_ENTRIES; i++) {
    owner[i] = pgtbl[i].owner;
    frame[i] = pgtbl[i].frame;
  }
}

static int same_as_snapshot (const unsigned int * owner, const unsigned int * frame)
{
  for (int i = 0; i < H_ENTRIES; i++)
    if (owner[i] != pgtbl[i].owner || frame[i] != pgtbl[i].frame)
      return 0;
  return 1;
}

static void rule_alloc (void * state, hegel_testcase * tc)
{
  sm_t * s = state;
  hegel_assume (tc, s->n < MAX_LIVE);
  unsigned long paddr = h_draw_paddr (tc);
  unsigned long size = h_draw_size (tc);
  int pages = h_kernel_pages (paddr, size);
  int expect = h_first_fit (pages);
  char msg[160];
  snprintf (msg, sizeof msg, "vdma_alloc (0x%lx, 0x%lx): %d pages, first fit %d",
            paddr, size, pages, expect);
  hegel_note (tc, msg);

  unsigned long laddr = vdma_alloc (paddr, size);
  if (expect < 0) {
    HEGEL_ASSERT (laddr == DMA_MAPPING_ERROR,
                  "no run of %d free entries, but vdma_alloc returned 0x%lx", pages, laddr);
    return;
  }
  HEGEL_ASSERT (laddr != DMA_MAPPING_ERROR,
                "a run of %d free entries starts at %d, but vdma_alloc failed", pages, expect);
  unsigned long want = ((unsigned long) expect << 12) + (paddr & (VDMA_PAGESIZE - 1));
  HEGEL_ASSERT (laddr == want, "vdma_alloc returned 0x%lx, first fit gives 0x%lx", laddr, want);
  s->a[s->n++] = (live_t) { laddr, paddr, size, expect, pages };
}

static void rule_alloc_invalid (void * state, hegel_testcase * tc)
{
  (void) state;
  unsigned long paddr, size;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:
    paddr = H_MAX_PADDR + 1 + (unsigned long) hegel_draw_u64 (tc, 0, 0xdfffffffUL);
    size = h_draw_size (tc);
    break;
  case 1:
    paddr = h_draw_paddr (tc);
    size = 0;
    break;
  default:
    paddr = h_draw_paddr (tc);
    size = H_MAX_SIZE + 1 + (unsigned long) hegel_draw_u64 (tc, 0, 0xffffffUL);
    break;
  }
  static unsigned int owner[H_ENTRIES], frame[H_ENTRIES];
  snapshot (owner, frame);
  unsigned long r = vdma_alloc (paddr, size);
  HEGEL_ASSERT (r == DMA_MAPPING_ERROR,
                "vdma_alloc (0x%lx, 0x%lx) with invalid arguments returned 0x%lx",
                paddr, size, r);
  HEGEL_ASSERT (same_as_snapshot (owner, frame), "a rejected vdma_alloc changed the table");
}

static bool pre_live (const void * state)
{
  return ((const sm_t *) state)->n > 0;
}

static void rule_free (void * state, hegel_testcase * tc)
{
  sm_t * s = state;
  int k = hegel_draw_int (tc, 0, s->n - 1);
  live_t m = s->a[k];
  int r = vdma_free (m.laddr);
  HEGEL_ASSERT (r == 0, "vdma_free (0x%lx) of a live mapping returned %d", m.laddr, r);
  s->a[k] = s->a[--s->n];
  for (int i = m.first; i < m.first + m.pages; i++)
    HEGEL_ASSERT (pgtbl[i].owner == VDMA_PAGE_EMPTY,
                  "entry %d of freed mapping 0x%lx still owned (0x%x)", i, m.laddr,
                  pgtbl[i].owner);
}

static void rule_free_bogus (void * state, hegel_testcase * tc)
{
  sm_t * s = state;
  int page = hegel_draw_int (tc, 0, H_ENTRIES - 1);
  unsigned long laddr = ((unsigned long) page << 12) + (unsigned long) hegel_draw_int (tc, 0, 4095);
  for (int k = 0; k < s->n; k++)
    hegel_assume (tc, s->a[k].laddr != laddr);
  static unsigned int owner[H_ENTRIES], frame[H_ENTRIES];
  snapshot (owner, frame);
  int r = vdma_free (laddr);
  HEGEL_ASSERT (r == -1, "vdma_free (0x%lx) of no mapping returned %d", laddr, r);
  HEGEL_ASSERT (same_as_snapshot (owner, frame),
                "vdma_free (0x%lx) of no mapping changed the table", laddr);
}

static void rule_translate (void * state, hegel_testcase * tc)
{
  sm_t * s = state;
  live_t m = s->a[hegel_draw_int (tc, 0, s->n - 1)];
  unsigned long k;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  k = 0; break;
  case 1:  k = m.size - 1; break;
  default: k = (unsigned long) hegel_draw_u64 (tc, 0, m.size - 1); break;
  }
  unsigned long p = vdma_log2phys (m.laddr + k);
  HEGEL_ASSERT (p == m.paddr + k,
                "vdma_log2phys (0x%lx + 0x%lx) = 0x%lx, mapping is of paddr 0x%lx",
                m.laddr, k, p, m.paddr);
  unsigned long l = vdma_phys2log (m.paddr + k);
  HEGEL_ASSERT (l != ~0UL, "vdma_phys2log (0x%lx) found nothing for a mapped address",
                m.paddr + k);
  HEGEL_ASSERT (vdma_log2phys (l) == m.paddr + k,
                "vdma_phys2log (0x%lx) = 0x%lx does not map back (0x%lx)",
                m.paddr + k, l, vdma_log2phys (l));
}

static void inv_table (const void * state, hegel_testcase * tc)
{
  (void) tc;
  const sm_t * s = state;
  int covered = 0;
  for (int k = 0; k < s->n; k++) {
    const live_t * m = &s->a[k];
    unsigned int frame = (unsigned int) (m->paddr & ~(unsigned long) (VDMA_PAGESIZE - 1));
    for (int i = m->first; i < m->first + m->pages; i++) {
      HEGEL_ASSERT (i < H_ENTRIES, "mapping 0x%lx runs past the table end (entry %d)",
                    m->laddr, i);
      HEGEL_ASSERT (pgtbl[i].owner == m->laddr,
                    "entry %d owner 0x%x, mapping 0x%lx owns it", i, pgtbl[i].owner, m->laddr);
      HEGEL_ASSERT (pgtbl[i].frame == frame, "entry %d frame 0x%x, expected 0x%x", i,
                    pgtbl[i].frame, frame);
      frame += VDMA_PAGESIZE;
    }
    covered += m->pages;
  }
  int owned = h_count_owned ();
  HEGEL_ASSERT (owned == covered, "%d owned entries, live mappings cover %d", owned, covered);
}

int main (void)
{
  hegel_state_machine * sm = hegel_state_machine_new (sm_setup, sm_teardown);
  hegel_state_machine_add_rule (sm, "alloc", rule_alloc);
  hegel_state_machine_add_rule (sm, "alloc_invalid", rule_alloc_invalid);
  hegel_state_machine_add_rule_with_precondition (sm, "free", pre_live, rule_free);
  hegel_state_machine_add_rule (sm, "free_bogus", rule_free_bogus);
  hegel_state_machine_add_rule_with_precondition (sm, "translate", pre_live, rule_translate);
  hegel_state_machine_add_invariant (sm, "table", inv_table);
  hegel_state_machine_run_n (sm, 500);
  hegel_state_machine_free (sm);
  return 0;
}
