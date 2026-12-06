/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The hpre_dfx debugfs counters (hpre_dfx_debug_init + hpre_atomic64_ops).
**
** Model: seven u64 counters.  Writing any file but overtime_thrhld accepts only 0 (resets
** that counter, other values -EINVAL and nothing changes); writing overtime_thrhld accepts
** any value, stores it, and resets over_thrhld_cnt (it reaches that counter by pointer
** arithmetic from its own slot: dfx_item - HPRE_OVERTIME_THRHLD).  Reads return the counter.
** A random sequence of increments (what hpre_crypto.c does), writes and reads, each checked
** against the model; files must be created with type == index under hpre_dfx.
** Expected green. */
#include "main_harness.h"

static void
test_dfx_atomic (hegel_testcase *tc)
{
  struct hm_fix f;
  struct hpre_dfx *dfx;
  u64 model[HPRE_DFX_FILE_NUM];
  char note[128];
  int i, nops, op;

  hm_init (&f, hm_draw_ver (tc), 0);
  hpre_dfx_debug_init (f.qm);
  dfx = f.hpre->debug.dfx;
  for (i = 0; i < HPRE_DFX_FILE_NUM; i++) {
    struct dentry *d = hm_find_file (hpre_dfx_files[i], 0);
    HEGEL_ASSERT (d && d->data == &dfx[i] && d->fops == &hpre_atomic64_ops,
                  "dfx file %s not bound to its counter", hpre_dfx_files[i]);
    HEGEL_ASSERT (dfx[i].type == (enum hpre_dfx_dbgfs_file)i, "dfx[%d].type %d", i,
                  (int)dfx[i].type);
    HEGEL_ASSERT (d->parent && d->parent->is_dir && strcmp (d->parent->name, "hpre_dfx") == 0,
                  "%s not under hpre_dfx", hpre_dfx_files[i]);
    model[i] = 0;
  }
  HEGEL_ASSERT (hm_find_file ("cap_regs", 0) != NULL, "cap_regs missing");

  nops = hegel_draw_int (tc, 1, 30);
  for (op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 2);
    int k = hegel_draw_int (tc, 0, HPRE_DFX_FILE_NUM - 1);
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (kind == 0) {                       /* the data path bumps a counter */
      u64 by = (u64)hegel_draw_int (tc, 1, 1000);
      dfx[k].value.counter = (s64)((u64)dfx[k].value.counter + by);   /* wraps, no UB */
      model[k] += by;
    } else if (kind == 1) {                /* user writes the file */
      u64 v = hegel_draw_bool (tc) ? 0 : hegel_draw_u64 (tc, 0, UINT64_MAX);
      int r = hpre_atomic64_ops.attr_set (&dfx[k], v);
      snprintf (note, sizeof (note), "op %d: write %s <- %llu: %d", op, hpre_dfx_files[k],
                (unsigned long long)v, r);
      hegel_note (tc, note);
      if (k == HPRE_OVERTIME_THRHLD) {
        HEGEL_ASSERT (r == 0, "overtime_thrhld rejected %llu", (unsigned long long)v);
        model[k] = v;
        model[HPRE_OVER_THRHLD_CNT] = 0;
      } else if (v == 0) {
        HEGEL_ASSERT (r == 0, "reset of %s rejected", hpre_dfx_files[k]);
        model[k] = 0;
      } else {
        HEGEL_ASSERT (r == -EINVAL, "%s accepted nonzero %llu", hpre_dfx_files[k],
                      (unsigned long long)v);
      }
    } else {                               /* user reads the file */
      u64 got = 0;
      int r = hpre_atomic64_ops.attr_get (&dfx[k], &got);
      HEGEL_ASSERT (r == 0 && got == model[k], "read %s = %llu, model %llu", hpre_dfx_files[k],
                    (unsigned long long)got, (unsigned long long)model[k]);
    }
    hegel_stop_span (tc, 0);
    for (i = 0; i < HPRE_DFX_FILE_NUM; i++)
      HEGEL_ASSERT ((u64)dfx[i].value.counter == model[i], "after op %d %s = %llu, model %llu",
                    op, hpre_dfx_files[i], (unsigned long long)dfx[i].value.counter,
                    (unsigned long long)model[i]);
  }

  hm_fini (&f);
}

int
main (void)
{
  hegel_run_test_n (test_dfx_atomic, 1000);
  return 0;
}
