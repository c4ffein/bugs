/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Per-cluster register arithmetic in hpre_main.c, against a register model.
**
** Every per-cluster user computes the cluster's base on its own: hpre_set_cluster
** (i * HPRE_CLSTR_ADDR_INTRVL + HPRE_CORE_ENB / _INI_CFG / _INI_STATUS),
** hpre_{enable,disable}_clock_gate (+ HPRE_CLUSTER_DYN_CTL / HPRE_CORE_SHB_CFG),
** hpre_cnt_regs_clear (HPRE_CLSTR_BASE + i * 0x1000 + HPRE_CLUSTER_INQURY),
** hpre_show_last_regs_init / hpre_show_last_dfx_regs and the debugfs regsets
** (hpre_cluster_offsets[i] + hpre_cluster_dfx_regs[j]).  Model: cluster i lives at
** HPRE_CLSTR_BASE + i * 0x1000; clusters >= clusters_num are never touched; read-modify-write
** registers keep their other bits.
**
** Sequence per case: hpre_pre_store_cap_reg -> hpre_set_user_domain_and_cache (hw_init,
** with drawn ready/not-ready status registers, SVA prefetch cap, use_sva, ACPI DSM result)
** -> hpre_disable_clock_gate -> hpre_cnt_regs_clear -> hpre_show_last_regs_init /
** _show_last_dfx_regs / _uninit -> hpre_debugfs_init and every "regs"/"cap_regs" show.
** The MMIO window ends right after cluster 3, so an index past HPRE_CLUSTERS_NUM_MAX is an
** ASan report.  Expected green. */
#include "main_harness.h"

#define CL(i, off) (HPRE_CLSTR_BASE + (u32)(i) * HPRE_CLSTR_ADDR_INTRVL + (u32)(off))

/* the four cluster-relative offsets the code writes, relative to the cluster's base */
#define CL_CORE_ENB     HPRE_CORE_EN_OFFSET
#define CL_INI_CFG      HPRE_CORE_INI_CFG_OFFSET
#define CL_INI_STATUS   HPRE_CORE_INI_STATUS_OFFSET
#define CL_DYN_CTL      (HPRE_CLUSTER_DYN_CTL - HPRE_CLSTR_BASE)
#define CL_SHB_CFG      (HPRE_CORE_SHB_CFG - HPRE_CLSTR_BASE)
#define CL_INQURY       HPRE_CLUSTER_INQURY

/* No logged write may land in the block of a cluster >= n. */
static void
assert_no_write_past (int n, const char *phase)
{
  int k;
  for (k = 0; k < kshim_mmio.nlog; k++) {
    u32 off = kshim_mmio.log_off[k];
    if (off >= HPRE_CLSTR_BASE) {
      int cl = (int)((off - HPRE_CLSTR_BASE) / HPRE_CLSTR_ADDR_INTRVL);
      HEGEL_ASSERT (cl < n, "%s wrote 0x%x (cluster %d) with only %d clusters", phase, off,
                    cl, n);
    }
  }
  HEGEL_ASSERT (kshim_mmio.stray == 0, "%s: %d writes outside the MMIO window", phase,
                kshim_mmio.stray);
}

static void
test_cluster_regs (hegel_testcase *tc)
{
  struct hm_fix f;
  char note[200];
  u32 ver = hm_draw_ver (tc);
  u32 cap_ver = (ver >= QM_HW_V3 && hegel_draw_bool (tc)) ? 1u : 0u;
  u32 mask, dyn0[HPRE_CLUSTERS_NUM_MAX], shb0[HPRE_CLUSTERS_NUM_MAX];
  u32 peh0 = 0, ruser0 = 0, wuser0 = 0, gate0, auto0;
  int n, i, j, bad, rd_ready, dsm_fail, want, ret, idx;
  int com = (int)ARRAY_SIZE (hpre_com_dfx_regs), per = (int)ARRAY_SIZE (hpre_cluster_dfx_regs);

  hm_init (&f, ver, cap_ver);
  if (cap_ver) {
    n = hegel_draw_int (tc, 0, HPRE_CLUSTERS_NUM_MAX);
    hm_set (&f, 0x313c, ((u32)n << 20) | (2u << 16) | (0xAu << 8) | 0xAu);
    hm_set (&f, 0x3140, (u32)hegel_draw_u64 (tc, 0, 0x3FF));      /* HPRE_CORE_EN */
  }
  if (hpre_pre_store_cap_reg (f.qm) != 0) {
    hegel_health_fail ("pre_store failed with an in-range cluster count");
    return;
  }
  n = hpre_get_clusters_num (f.qm);
  mask = f.qm->cap_tables.dev_cap_table[HPRE_CORE_EN].cap_val;

  /* hardware state the init sequence polls / read-modify-writes */
  rd_ready = hegel_draw_int (tc, 0, 9) != 0;
  if (rd_ready)
    hm_set (&f, HPRE_RDCHN_INI_ST, 1);
  bad = hegel_draw_int (tc, 0, 3) == 0 ? hegel_draw_int (tc, 0, HPRE_CLUSTERS_NUM_MAX - 1) : -1;
  for (i = 0; i < HPRE_CLUSTERS_NUM_MAX; i++) {
    u32 st = mask | (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    if (i == bad && mask)
      st &= ~(mask & (0u - mask));                 /* drop the lowest required core */
    hm_set (&f, CL (i, CL_INI_STATUS), st);
    dyn0[i] = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    shb0[i] = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    hm_set (&f, CL (i, CL_DYN_CTL), dyn0[i]);
    hm_set (&f, CL (i, CL_SHB_CFG), shb0[i]);
    hm_set (&f, CL (i, CL_INQURY), 0xFFFFFFFFu);
  }
  gate0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  auto0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  hm_set (&f, HPRE_CLKGATE_CTL, gate0);
  hm_set (&f, HPRE_PEH_CFG_AUTO_GATE, auto0);
  if (ver == QM_HW_V2) {
    peh0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    ruser0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    wuser0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    hm_set (&f, QM_PEH_AXUSER_CFG, peh0);
    hm_set (&f, HPRE_DATA_RUSER_CFG, ruser0);
    hm_set (&f, HPRE_DATA_WUSER_CFG, wuser0);
  }
  f.qm->use_sva = hegel_draw_bool (tc);
  if (hegel_draw_bool (tc))
    set_bit (QM_SUPPORT_SVA_PREFETCH, &f.qm->caps);
  dsm_fail = ver == QM_HW_V2 && hegel_draw_int (tc, 0, 9) == 0;
  kshim_acpi_dsm_fail = dsm_fail;

  if (!rd_ready || (bad >= 0 && bad < n && mask))
    want = -ETIMEDOUT;
  else if (dsm_fail)
    want = -EIO;
  else
    want = 0;
  snprintf (note, sizeof (note), "ver 0x%x cap_ver %u clusters %d core mask 0x%x rd_ready %d "
            "bad cluster %d dsm_fail %d use_sva %d -> want %d", ver, cap_ver, n, mask, rd_ready,
            bad, dsm_fail, (int)f.qm->use_sva, want);
  hegel_note (tc, note);

  /* ---- hw_init ---- */
  kshim_mmio_log_reset ();
  ret = hpre_set_user_domain_and_cache (f.qm);
  HEGEL_ASSERT (ret == want, "hw_init returned %d, want %d", ret, want);
  assert_no_write_past (n, "hw_init");
  HEGEL_ASSERT (hm_reg (&f, HPRE_TYPES_ENB) == (ver >= QM_HW_V3 ? 3u : 1u),
                "HPRE_TYPES_ENB 0x%x on ver 0x%x", hm_reg (&f, HPRE_TYPES_ENB), ver);
  if (rd_ready) {
    int last = (bad >= 0 && bad < n && mask) ? bad : n - 1;   /* clusters configured */
    for (i = 0; i <= last; i++) {
      HEGEL_ASSERT (hm_reg (&f, CL (i, CL_CORE_ENB)) == mask,
                    "cluster %d CORE_ENB 0x%x, mask 0x%x", i, hm_reg (&f, CL (i, CL_CORE_ENB)),
                    mask);
      HEGEL_ASSERT (hm_reg (&f, CL (i, CL_INI_CFG)) == 1, "cluster %d INI_CFG not started", i);
    }
    for (i = last + 1; i < HPRE_CLUSTERS_NUM_MAX; i++)
      HEGEL_ASSERT (hm_reg (&f, CL (i, CL_INI_CFG)) == 0,
                    "cluster %d started after a timeout / beyond %d clusters", i, n);
  }
  if (ret == 0) {
    if (ver >= QM_HW_V3) {
      HEGEL_ASSERT (hm_reg (&f, HPRE_CLKGATE_CTL) == (gate0 | HPRE_CLKGATE_CTL_EN),
                    "CLKGATE_CTL 0x%x from 0x%x", hm_reg (&f, HPRE_CLKGATE_CTL), gate0);
      HEGEL_ASSERT (hm_reg (&f, HPRE_PEH_CFG_AUTO_GATE) == (auto0 | HPRE_PEH_CFG_AUTO_GATE_EN),
                    "PEH_CFG_AUTO_GATE 0x%x from 0x%x", hm_reg (&f, HPRE_PEH_CFG_AUTO_GATE),
                    auto0);
      for (i = 0; i < n; i++) {
        HEGEL_ASSERT (hm_reg (&f, CL (i, CL_DYN_CTL)) == (dyn0[i] | HPRE_CLUSTER_DYN_CTL_EN),
                      "cluster %d DYN_CTL 0x%x from 0x%x", i, hm_reg (&f, CL (i, CL_DYN_CTL)),
                      dyn0[i]);
        HEGEL_ASSERT (hm_reg (&f, CL (i, CL_SHB_CFG)) == (shb0[i] | (u32)HPRE_CORE_GATE_EN),
                      "cluster %d SHB_CFG 0x%x from 0x%x", i, hm_reg (&f, CL (i, CL_SHB_CFG)),
                      shb0[i]);
      }
    } else {
      HEGEL_ASSERT (hm_reg (&f, HPRE_CLKGATE_CTL) == gate0, "V2 touched CLKGATE_CTL");
      HEGEL_ASSERT (hm_reg (&f, QM_PEH_AXUSER_CFG) ==
                    ((peh0 & ~(u32)(HPRE_QM_BME_FLR | HPRE_QM_SRIOV_FLR)) | HPRE_QM_PM_FLR),
                    "PEH_AXUSER_CFG 0x%x from 0x%x", hm_reg (&f, QM_PEH_AXUSER_CFG), peh0);
      {
        u32 b = (u32)BIT (HPRE_PASID_EN_BIT);
        u32 wr = f.qm->use_sva ? (ruser0 | b) : (ruser0 & ~b);
        u32 ww = f.qm->use_sva ? (wuser0 | b) : (wuser0 & ~b);
        HEGEL_ASSERT (hm_reg (&f, HPRE_DATA_RUSER_CFG) == wr &&
                      hm_reg (&f, HPRE_DATA_WUSER_CFG) == ww, "PASID bits wrong for use_sva %d",
                      (int)f.qm->use_sva);
      }
    }
    for (i = n; i < HPRE_CLUSTERS_NUM_MAX; i++)
      HEGEL_ASSERT (hm_reg (&f, CL (i, CL_DYN_CTL)) == dyn0[i] &&
                    hm_reg (&f, CL (i, CL_SHB_CFG)) == shb0[i],
                    "clock gate touched cluster %d of %d", i, n);
  }

  /* ---- clock gate off ---- */
  kshim_mmio_log_reset ();
  hpre_disable_clock_gate (f.qm);
  assert_no_write_past (n, "disable_clock_gate");
  if (ver >= QM_HW_V3) {
    for (i = 0; i < n; i++)
      HEGEL_ASSERT (!(hm_reg (&f, CL (i, CL_DYN_CTL)) & HPRE_CLUSTER_DYN_CTL_EN) &&
                    !(hm_reg (&f, CL (i, CL_SHB_CFG)) & (u32)HPRE_CORE_GATE_EN),
                    "cluster %d gate still on", i);
    HEGEL_ASSERT (!(hm_reg (&f, HPRE_CLKGATE_CTL) & HPRE_CLKGATE_CTL_EN), "CLKGATE_CTL on");
  } else {
    HEGEL_ASSERT (kshim_mmio.nlog == 0, "V2 disable_clock_gate wrote %d registers",
                  kshim_mmio.nlog);
  }

  /* ---- counters clear ---- */
  hm_set (&f, HPRE_CTRL_CNT_CLR_CE, 0xFFFFFFFFu);
  kshim_mmio_log_reset ();
  hpre_cnt_regs_clear (f.qm);
  assert_no_write_past (n, "cnt_regs_clear");
  for (i = 0; i < HPRE_CLUSTERS_NUM_MAX; i++)
    HEGEL_ASSERT (hm_reg (&f, CL (i, CL_INQURY)) == (i < n ? 0u : 0xFFFFFFFFu),
                  "cluster %d INQURY 0x%x after clear (%d clusters)", i,
                  hm_reg (&f, CL (i, CL_INQURY)), n);
  HEGEL_ASSERT (hm_reg (&f, HPRE_CTRL_CNT_CLR_CE) == 0, "rdclr_en not cleared");
  HEGEL_ASSERT (hm_debug_regs_clear_calls == 1, "qm debug regs cleared %d times",
                hm_debug_regs_clear_calls);

  /* ---- last words ---- */
  HEGEL_ASSERT (hpre_show_last_regs_init (f.qm) == 0, "show_last_regs_init failed");
  for (i = 0; i < com; i++)
    HEGEL_ASSERT (f.qm->debug.last_words[i] == hm_reg (&f, (u32)hpre_com_dfx_regs[i].offset),
                  "last_words[%d] != common reg 0x%lx", i, hpre_com_dfx_regs[i].offset);
  for (i = 0; i < n; i++)
    for (j = 0; j < per; j++) {
      idx = com + i * per + j;
      HEGEL_ASSERT (f.qm->debug.last_words[idx] ==
                    hm_reg (&f, CL (i, hpre_cluster_dfx_regs[j].offset)),
                    "last_words[%d] != cluster %d reg +0x%lx", idx, i,
                    hpre_cluster_dfx_regs[j].offset);
    }
  for (i = 0; i < n; i++)
    hm_set (&f, CL (i, hpre_cluster_dfx_regs[hegel_draw_int (tc, 0, per - 1)].offset),
            (u32)hegel_draw_u64 (tc, 0, UINT32_MAX));
  hpre_show_last_dfx_regs (f.qm);
  hpre_show_last_regs_uninit (f.qm);
  HEGEL_ASSERT (f.qm->debug.last_words == NULL, "last_words not released");

  /* ---- debugfs: every regset dump reads only inside the window ---- */
  HEGEL_ASSERT (hpre_debugfs_init (f.qm) == 0, "hpre_debugfs_init failed");
  HEGEL_ASSERT (hm_count_files ("regs") == 1 + n, "%d regs files for %d clusters",
                hm_count_files ("regs"), n);
  for (i = 0; i < kshim_ndentry; i++) {
    struct dentry *d = &kshim_dentry[i];
    if (!d->is_dir && d->fops && d->fops->show) {
      struct seq_file *s = calloc (1, sizeof (*s));
      if (!s)
        break;
      s->private = d->data;
      HEGEL_ASSERT (d->fops->show (s, NULL) == 0, "show of %s failed", d->name);
      free (s);
    }
  }
  for (i = 0; i < n; i++) {
    struct dentry *d = hm_find_file ("regs", 1 + i);
    struct debugfs_regset32 *rs = d ? d->data : NULL;
    HEGEL_ASSERT (rs && (u8 *)rs->base == f.mmio + CL (i, 0),
                  "cluster %d regset base off by 0x%lx", i,
                  rs ? (long)((u8 *)rs->base - (f.mmio + CL (i, 0))) : 0L);
  }

  hm_fini (&f);
}

int
main (void)
{
  hegel_run_test_n (test_cluster_regs, 1000);
  return 0;
}
