/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_ctrl_debug_write on clusterN/cluster_ctrl (HPRE_CLUSTER_CTRL).
**
** Model: cluster file N (created by hpre_cluster_debugfs_init with index N + 1) writes the
** parsed value to HPRE_CLSTR_BASE + N * 0x1000 + HPRE_CLUSTER_INQURY, a 32-bit register,
** and touches no other register.  A value that does not fit the 32-bit register must be
** rejected, not silently truncated (kstrtoul parses into unsigned long; the write helper
** takes u32).  Strings of 20+ bytes get -ENOSPC.
**
** The cluster count comes from the HPRE_CORE_INFO capability register (cap_ver != 0 on a
** V3+ part), drawn 1..4.  Expected red: "4294967296" is accepted and writes 0. */
#include "main_harness.h"
#include "main_values.h"

static void
test_ctrl_write_cluster (hegel_testcase *tc)
{
  struct hm_fix f;
  struct dentry *d;
  struct file filp;
  char buf[64], note[192];
  uint64_t v;
  u32 pre, post, inq_off;
  int nclusters, ci, len, k;
  loff_t pos;
  ssize_t r;

  hm_init (&f, hegel_draw_bool (tc) ? QM_HW_V3 : QM_HW_V4, 1);
  nclusters = hegel_draw_int (tc, 1, HPRE_CLUSTERS_NUM_MAX);
  hm_set (&f, 0x313c, ((u32)nclusters << 20) | (2u << 16) | (0xAu << 8) | 0xAu);
  if (hpre_pre_store_cap_reg (f.qm) != 0 || hpre_ctrl_debug_init (f.qm) != 0) {
    hegel_health_fail ("hpre: debugfs setup failed");
    return;
  }
  HEGEL_ASSERT (hm_count_files ("cluster_ctrl") == nclusters,
                "%d cluster_ctrl files for %d clusters", hm_count_files ("cluster_ctrl"),
                nclusters);

  ci = hegel_draw_int (tc, 0, nclusters - 1);
  d = hm_find_file ("cluster_ctrl", ci);
  if (!d) {
    hegel_health_fail ("hpre: cluster_ctrl file missing");
    return;
  }
  inq_off = HPRE_CLSTR_BASE + (u32)ci * HPRE_CLSTR_ADDR_INTRVL + HPRE_CLUSTER_INQURY;
  pre = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  hm_set (&f, inq_off, pre);

  v = hmv_draw_u64 (tc);
  len = hmv_format (tc, v, buf, sizeof (buf));
  snprintf (note, sizeof (note), "%d clusters, cluster%d: write \"%.*s\" (len %d, v=%llu = 0x%llx)",
            nclusters, ci, len && buf[len - 1] == '\n' ? len - 1 : len, buf, len,
            (unsigned long long)v, (unsigned long long)v);
  hegel_note (tc, note);

  kshim_mmio_log_reset ();
  filp.private_data = d->data;
  pos = 0;
  r = hpre_ctrl_debug_write (&filp, buf, (size_t)len, &pos);
  post = hm_reg (&f, inq_off);
  snprintf (note, sizeof (note), "returned %zd, INQURY 0x%08x -> 0x%08x, %d register writes", r,
            pre, post, kshim_mmio.nlog);
  hegel_note (tc, note);

  if (len >= HPRE_DBGFS_VAL_MAX_LEN) {
    HEGEL_ASSERT (r == -ENOSPC, "len %d but write returned %zd", len, r);
    HEGEL_ASSERT (kshim_mmio.nlog == 0, "rejected write touched a register");
  } else if (v <= UINT32_MAX) {
    HEGEL_ASSERT (r == len, "valid value %llu rejected: %zd", (unsigned long long)v, r);
    HEGEL_ASSERT (post == (u32)v, "INQURY = 0x%08x after writing %llu", post,
                  (unsigned long long)v);
    HEGEL_ASSERT (kshim_mmio.nlog == 1 && kshim_mmio.log_off[0] == inq_off,
                  "cluster%d write hit %d registers, first at 0x%x (want 0x%x)", ci,
                  kshim_mmio.nlog, kshim_mmio.nlog ? kshim_mmio.log_off[0] : 0, inq_off);
  } else {
    HEGEL_ASSERT (r < 0, "value %llu (0x%llx) does not fit the 32-bit register but write "
                  "returned %zd and wrote 0x%08x", (unsigned long long)v,
                  (unsigned long long)v, r, post);
    HEGEL_ASSERT (kshim_mmio.nlog == 0, "rejected value touched a register");
  }

  /* No other cluster's INQURY register moved. */
  for (k = 0; k < nclusters; k++) {
    u32 off = HPRE_CLSTR_BASE + (u32)k * HPRE_CLSTR_ADDR_INTRVL + HPRE_CLUSTER_INQURY;
    if (k != ci)
      HEGEL_ASSERT (hm_reg (&f, off) == 0, "cluster%d write changed cluster%d", ci, k);
  }

  hm_fini (&f);
}

int
main (void)
{
  hegel_run_test_n (test_ctrl_write_cluster, 1000);
  return 0;
}
