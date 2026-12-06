/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* __flush_cache_all / flush_cache_leaf (arch/loongarch/mm/cache.c), with
** the leaves set up by the real cpu_cache_init and cacop recorded.
**
** Properties (contract of "flush all caches" with index operations):
**  - if the last leaf is inclusive, only that leaf is flushed; otherwise
**    every present leaf is flushed;
**  - a flushed leaf is walked once per node (once if private, else
**    loongson_sysconf.nr_nodes times), node n's operations falling in node
**    n's address window (CSR_DMW0_BASE + n << NODE_ADDRSPACE_SHIFT);
**  - within each node every (set, way) index pair is hit exactly once,
**    with set = (offset / linesz) mod sets and way = offset mod linesz
**    (the geometry is drawn with ways <= linesz so the pair is well
**    defined);
**  - nothing else is flushed. */
#include "cache_common.h"

#define MAX_NODES 4

static void test_flush_all (hegel_testcase *tc)
{
  reset_cpu ();
  fake_cfg16 = (unsigned int) hegel_draw_int (tc, 1, (1 << 17) - 1);
  unsigned ways[CACHE_LEAVES_MAX], sets[CACHE_LEAVES_MAX], linesz[CACHE_LEAVES_MAX];
  for (int i = 0; i < CACHE_LEAVES_MAX; i++)
    fake_leafcfg[i] = draw_leaf_cfg (tc, &ways[i], &sets[i], &linesz[i]);
  loongson_sysconf.nr_nodes = hegel_draw_int (tc, 1, MAX_NODES);

  cpu_cache_init ();
  int n = cpu_data[0].cache_leaves_present;
  hegel_assume (tc, n > 0);

  char note[128];
  snprintf (note, sizeof note, "cfg16=0x%x leaves=%d nodes=%d", fake_cfg16, n,
            loongson_sysconf.nr_nodes);
  hegel_note (tc, note);

  flush_cap = (size_t) CACHE_LEAVES_MAX * MAX_NODES * 64 * 16;
  flush_log = hegel_alloc (tc, flush_cap * sizeof *flush_log);
  __flush_cache_all ();

  struct cache_desc *L = cpu_data[0].cache_leaves;
  bool only_last = cache_inclusive (&L[n - 1]);
  size_t want = 0;
  for (int i = 0; i < n; i++) {
    if (only_last && i != n - 1)
      continue;
    int nodes = cache_private (&L[i]) ? 1 : loongson_sysconf.nr_nodes;
    want += (size_t) nodes * L[i].sets * L[i].ways;
  }
  HEGEL_ASSERT (flush_n == want, "%zu cacop calls, expected %zu", flush_n, want);

  /* hit[leaf][node][set][way] */
  unsigned char *hit = hegel_alloc (tc, (size_t) CACHE_LEAVES_MAX * MAX_NODES * 64 * 16);
#define HIT(l, nd, s, w) hit[((((size_t) (l) * MAX_NODES + (nd)) * 64 + (s)) * 16) + (w)]
  for (size_t k = 0; k < flush_n && k < flush_cap; k++) {
    int lf = flush_log[k].leaf;
    HEGEL_ASSERT (lf >= 0 && lf < n, "flushed leaf %d of %d", lf, n);
    HEGEL_ASSERT (!only_last || lf == n - 1, "flushed inner leaf %d under inclusive LLC", lf);
    struct cache_desc *c = &L[lf];
    int nodes = cache_private (c) ? 1 : loongson_sysconf.nr_nodes;
    unsigned long off = flush_log[k].addr - (unsigned long) CSR_DMW0_BASE;
    unsigned long node = off >> NODE_ADDRSPACE_SHIFT;
    unsigned long within = off & ((1UL << NODE_ADDRSPACE_SHIFT) - 1);
    HEGEL_ASSERT (node < (unsigned long) nodes, "leaf %d: address 0x%lx in node %lu of %d", lf,
                  flush_log[k].addr, node, nodes);
    unsigned long set = (within / c->linesz) % c->sets, way = within % c->linesz;
    HEGEL_ASSERT (way < c->ways, "leaf %d: way %lu >= ways %u", lf, way, c->ways);
    HEGEL_ASSERT (HIT (lf, node, set, way) == 0, "leaf %d node %lu set %lu way %lu twice", lf,
                  node, set, way);
    HIT (lf, node, set, way) = 1;
  }
}

int main (void)
{
  hegel_run_test_n (test_flush_all, 500);
  return 0;
}
