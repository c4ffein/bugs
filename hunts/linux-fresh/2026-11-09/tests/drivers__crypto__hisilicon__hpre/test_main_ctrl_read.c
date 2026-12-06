/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_ctrl_debug_read on rdclr_en and clusterN/cluster_ctrl.
**
** Model: reading a file in chunks of arbitrary sizes, advancing *pos, returns exactly
** "%u\n" of the register (rdclr_en: HPRE_CTRL_CNT_CLR_CE & 1; cluster N:
** HPRE_CLSTR_BASE + N * 0x1000 + HPRE_CLSTR_ADDR_INQRY_RSLT) and then 0 (EOF); a read never
** writes a register; a failing hisi_qm_get_dfx_access is passed through.
** Also a write-then-read roundtrip on rdclr_en for "0"/"1".  Expected green. */
#include "main_harness.h"

static void
test_ctrl_read (hegel_testcase *tc)
{
  struct hm_fix f;
  struct dentry *d;
  struct file filp;
  char out[64], want[32], note[128];
  size_t got = 0;
  int nclusters, which, guard;
  u32 regval, shown;
  loff_t pos = 0;

  hm_init (&f, QM_HW_V3, 1);
  nclusters = hegel_draw_int (tc, 1, HPRE_CLUSTERS_NUM_MAX);
  hm_set (&f, 0x313c, ((u32)nclusters << 20) | (2u << 16) | (0xAu << 8) | 0xAu);
  if (hpre_pre_store_cap_reg (f.qm) != 0 || hpre_ctrl_debug_init (f.qm) != 0) {
    hegel_health_fail ("hpre: debugfs setup failed");
    return;
  }

  which = hegel_draw_int (tc, 0, nclusters);       /* 0 = rdclr_en, k = cluster k-1 */
  regval = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  if (which == 0) {
    d = hm_find_file ("rdclr_en", 0);
    hm_set (&f, HPRE_CTRL_CNT_CLR_CE, regval);
    shown = regval & HPRE_CTRL_CNT_CLR_CE_BIT;
  } else {
    d = hm_find_file ("cluster_ctrl", which - 1);
    hm_set (&f, HPRE_CLSTR_BASE + (u32)(which - 1) * HPRE_CLSTR_ADDR_INTRVL +
                HPRE_CLSTR_ADDR_INQRY_RSLT, regval);
    shown = regval;
  }
  if (!d) {
    hegel_health_fail ("hpre: debugfs file missing");
    return;
  }
  snprintf (want, sizeof (want), "%u\n", shown);
  snprintf (note, sizeof (note), "file %d of %d clusters, reg 0x%08x, want \"%u\\n\"", which,
            nclusters, regval, shown);
  hegel_note (tc, note);

  filp.private_data = d->data;
  kshim_mmio_log_reset ();

  if (hegel_draw_int (tc, 0, 9) == 0) {
    hm_dfx_access_ret = -EAGAIN;
    HEGEL_ASSERT (hpre_ctrl_debug_read (&filp, out, sizeof (out), &pos) == -EAGAIN,
                  "dfx access error not passed through");
    hm_dfx_access_ret = 0;
  }

  for (guard = 0; guard < 64; guard++) {
    size_t chunk = (size_t)hegel_draw_int (tc, 1, 24);
    ssize_t r;
    if (got + chunk > sizeof (out))
      chunk = sizeof (out) - got;
    r = hpre_ctrl_debug_read (&filp, out + got, chunk, &pos);
    HEGEL_ASSERT (r >= 0, "read returned %zd", r);
    if (r == 0)
      break;
    HEGEL_ASSERT ((size_t)r <= chunk, "read returned %zd for a %zu-byte buffer", r, chunk);
    got += (size_t)r;
    HEGEL_ASSERT ((size_t)pos == got, "pos %lld after %zu bytes", (long long)pos, got);
    if (got == sizeof (out))
      break;
  }
  HEGEL_ASSERT (got == strlen (want) && memcmp (out, want, got) == 0,
                "read \"%.*s\" (%zu bytes), want \"%s\"", (int)got, out, got, want);
  HEGEL_ASSERT (kshim_mmio.nlog == 0, "read wrote %d registers", kshim_mmio.nlog);

  if (which == 0) {
    int bit = hegel_draw_bool (tc);
    loff_t wp = 0, rp = 0;
    char rb[8];
    ssize_t n;
    HEGEL_ASSERT (hpre_ctrl_debug_write (&filp, bit ? "1\n" : "0\n", 2, &wp) == 2,
                  "write of %d failed", bit);
    n = hpre_ctrl_debug_read (&filp, rb, sizeof (rb), &rp);
    HEGEL_ASSERT (n == 2 && rb[0] == (bit ? '1' : '0') && rb[1] == '\n',
                  "wrote %d, read back %zd bytes \"%.*s\"", bit, n, n > 0 ? (int)n : 0, rb);
  }

  hm_fini (&f);
}

int
main (void)
{
  hegel_run_test_n (test_ctrl_read, 1000);
  return 0;
}
