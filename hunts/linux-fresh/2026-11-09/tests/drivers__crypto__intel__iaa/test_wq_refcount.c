/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (model): requests in flight hold a ref on their wq
** (iaa_wq_get ... iaa_wq_put, as iaa_comp_acompress / the async completion
** do).  Removing a wq that still has refs defers its free to the last put
** (iaa_wq->remove).  For any interleaving of probe / remove / get / put:
** the bookkeeping matches the model, nothing is used after it is freed
** (ASan), and once every ref is dropped and the wqs are unbound again,
** no allocation made for them is left.
**
** Wq 0.0 stays bound throughout, so the driver never drops to zero
** devices (that path is test_wq_lifecycle.c's). */
#include "iaa_harness.h"

static void test_refcount (hegel_testcase *tc)
{
  int nwq[H_MAX_DEV], maxw[H_MAX_DEV];
  int ndev, d, w, i, nops;
  long baseline;
  char note[160];

  h_tc = tc;
  h_draw_topology (tc, 8, 2);
  ndev = hegel_draw_int (tc, 1, 3);
  for (d = 0; d < ndev; d++) {
    nwq[d] = hegel_draw_int (tc, 1, 3);
    maxw[d] = 3;
  }
  h_platform (ndev, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  HEGEL_ASSERT (h_probe (0, 0) == 0, "probe of the anchor wq 0.0 failed");
  baseline = kshim_live_allocs;

  nops = hegel_draw_int (tc, 1, 40);
  for (i = 0; i < nops; i++) {
    int op;
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    op = hegel_draw_int (tc, 0, 3);
    d = hegel_draw_int (tc, 0, ndev - 1);
    w = hegel_draw_int (tc, 0, h_devs[d].nwq - 1);
    switch (op) {
    case 0:   /* probe */
      if (!h_devs[d].bound[w]) {
        int ret;
        snprintf (note, sizeof note, "probe %d.%d", d, w);
        hegel_note (tc, note);
        ret = h_probe (d, w);
        if (h_devs[d].held[w] > 0)
          /* the old iaa_wq is still waiting for its last put */
          HEGEL_ASSERT (ret == -EBUSY, "re-probe of %d.%d with refs pending: %d", d, w, ret);
        else
          HEGEL_ASSERT (ret == 0, "probe of %d.%d failed with %d", d, w, ret);
      }
      break;
    case 1:   /* remove */
      if (h_devs[d].bound[w] && !(d == 0 && w == 0)) {
        snprintf (note, sizeof note, "remove %d.%d (refs held %d)", d, w, h_devs[d].held[w]);
        hegel_note (tc, note);
        h_remove (d, w);
      }
      break;
    case 2:   /* a request takes a ref */
      if (h_devs[d].bound[w]) {
        int ret;
        snprintf (note, sizeof note, "get %d.%d", d, w);
        hegel_note (tc, note);
        ret = h_get (d, w);
        HEGEL_ASSERT (ret == 0, "iaa_wq_get on bound wq %d.%d failed: %d", d, w, ret);
      }
      break;
    default:  /* a request completes */
      if (h_devs[d].held[w] > 0) {
        snprintf (note, sizeof note, "put %d.%d", d, w);
        hegel_note (tc, note);
        h_put (d, w);
      }
      break;
    }
    hegel_stop_span (tc, 0);
    h_check_bookkeeping ();
    h_check_wq_table ();
  }

  /* drain: complete every request, unbind everything but the anchor */
  for (d = 0; d < ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      while (h_devs[d].held[w] > 0)
        h_put (d, w);
  for (d = 0; d < ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      if (h_devs[d].bound[w] && !(d == 0 && w == 0))
        h_remove (d, w);
  h_check_bookkeeping ();
  h_check_wq_table ();
  HEGEL_ASSERT (kshim_live_allocs == baseline,
                "%ld allocations left (beyond the anchor's) after draining",
                kshim_live_allocs - baseline);
}

int main (void)
{
  h_run (test_refcount, 1500);
  return 0;
}
