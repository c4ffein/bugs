/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The two capability tables of hpre_main.c against each other.
**
** hpre_basic_info is what the driver USES (hpre_err_info_init's error/reset masks through
** hisi_qm_get_hw_info, cluster/core counts); hpre_cap_query_info is what
** hpre_pre_store_cap_reg STORES into qm->cap_tables.dev_cap_table, which the driver also
** uses (hpre_get_clusters_num, hpre_check_alg_support, hpre_set_cluster's core mask) and
** prints in debugfs cap_regs.  Rows naming the same register describe the same quantity,
** so for every hardware version (V2..V5) and cap_ver (0 = table defaults, else read the
** registers, whose contents are drawn) the two must agree after the basic row's shift/mask.
**
** Also: each table's .type equals its index (the code indexes both by enum);
** hpre_check_alg_support(qm, alg) == ((alg & DRV_ALG_BITMAP) != 0); hpre_pre_store_cap_reg
** fails exactly when the cluster count exceeds HPRE_CLUSTERS_NUM_MAX; hpre_create_qp rejects
** types other than 0/1 without asking the QM for a queue.
**
** Suspect: QM reset mask defaults differ — hpre_basic_info[HPRE_QM_RESET_MASK_CAP] has
** v2 0xC37 / v3 0x6C37, hpre_cap_query_info[QM_RAS_NFE_RESET] has 0xC77 / 0x6C77 for the
** same register 0x3128.  Expected red. */
#include "main_harness.h"

struct pair { int basic; int query; const char *what; };

static const struct pair pairs[] = {
  { HPRE_QM_NFE_MASK_CAP,        QM_RAS_NFE_TYPE,      "QM NFE mask" },
  { HPRE_QM_RESET_MASK_CAP,      QM_RAS_NFE_RESET,     "QM NFE reset mask" },
  { HPRE_QM_CE_MASK_CAP,         QM_RAS_CE_TYPE,       "QM CE mask" },
  { HPRE_NFE_MASK_CAP,           HPRE_RAS_NFE_TYPE,    "HPRE NFE mask" },
  { HPRE_RESET_MASK_CAP,         HPRE_RAS_NFE_RESET,   "HPRE NFE reset mask" },
  { HPRE_CE_MASK_CAP,            HPRE_RAS_CE_TYPE,     "HPRE CE mask" },
  { HPRE_CLUSTER_NUM_CAP,        HPRE_CORE_INFO,       "cluster count" },
  { HPRE_CORE_TYPE_NUM_CAP,      HPRE_CORE_INFO,       "core type count" },
  { HPRE_CORE_NUM_CAP,           HPRE_CORE_INFO,       "core count" },
  { HPRE_CLUSTER_CORE_NUM_CAP,   HPRE_CORE_INFO,       "cores per cluster" },
  { HPRE_CORE_ENABLE_BITMAP_CAP, HPRE_CORE_EN,         "core enable bitmap" },
  { HPRE_DRV_ALG_BITMAP_CAP,     HPRE_DRV_ALG_BITMAP,  "driver alg bitmap" },
  { HPRE_DEV_ALG_BITMAP_CAP,     HPRE_ALG_BITMAP,      "device alg bitmap" },
  { HPRE_CORE1_ALG_BITMAP_CAP,   HPRE_CORE1_BITMAP_CAP, "core1 alg bitmap" },
  { HPRE_CORE2_ALG_BITMAP_CAP,   HPRE_CORE2_BITMAP_CAP, "core2 alg bitmap" },
  { HPRE_CORE3_ALG_BITMAP_CAP,   HPRE_CORE3_BITMAP_CAP, "core3 alg bitmap" },
  { HPRE_CORE4_ALG_BITMAP_CAP,   HPRE_CORE4_BITMAP_CAP, "core4 alg bitmap" },
  { HPRE_CORE5_ALG_BITMAP_CAP,   HPRE_CORE5_BITMAP_CAP, "core5 alg bitmap" },
  { HPRE_CORE6_ALG_BITMAP_CAP,   HPRE_CORE6_BITMAP_CAP, "core6 alg bitmap" },
  { HPRE_CORE7_ALG_BITMAP_CAP,   HPRE_CORE7_BITMAP_CAP, "core7 alg bitmap" },
  { HPRE_CORE8_ALG_BITMAP_CAP,   HPRE_CORE8_BITMAP_CAP, "core8 alg bitmap" },
  { HPRE_CORE9_ALG_BITMAP_CAP,   HPRE_CORE9_BITMAP_CAP, "core9 alg bitmap" },
  { HPRE_CORE10_ALG_BITMAP_CAP,  HPRE_CORE10_BITMAP_CAP, "core10 alg bitmap" },
};

static void
test_cap_tables (hegel_testcase *tc)
{
  struct hm_fix f;
  char note[200];
  u32 ver = hm_draw_ver (tc);
  u32 cap_ver = (ver >= QM_HW_V3 && hegel_draw_bool (tc)) ? 1u : 0u;
  size_t i;
  int ret, clusters;

  /* static: .type == index in both tables */
  for (i = 0; i < ARRAY_SIZE (hpre_basic_info); i++)
    HEGEL_ASSERT (hpre_basic_info[i].type == i, "hpre_basic_info[%zu].type = %u", i,
                  hpre_basic_info[i].type);
  for (i = 0; i < ARRAY_SIZE (hpre_cap_query_info); i++)
    HEGEL_ASSERT (hpre_cap_query_info[i].type == i, "hpre_cap_query_info[%zu].type = %u", i,
                  hpre_cap_query_info[i].type);

  hm_init (&f, ver, cap_ver);
  if (cap_ver) {
    /* capability registers: every query row's register gets a drawn value */
    for (i = 0; i < ARRAY_SIZE (hpre_cap_query_info); i++)
      hm_set (&f, hpre_cap_query_info[i].offset, (u32)hegel_draw_u64 (tc, 0, UINT32_MAX));
  }
  clusters = (int)((hisi_qm_get_cap_value (f.qm, hpre_cap_query_info, HPRE_CORE_INFO, cap_ver)
                    >> 20) & 0xF);
  snprintf (note, sizeof (note), "ver 0x%x cap_ver %u clusters %d", ver, cap_ver, clusters);
  hegel_note (tc, note);

  ret = hpre_pre_store_cap_reg (f.qm);
  if (clusters > HPRE_CLUSTERS_NUM_MAX) {
    HEGEL_ASSERT (ret == -EINVAL, "pre_store accepted %d clusters (ret %d)", clusters, ret);
    hm_fini (&f);
    return;
  }
  HEGEL_ASSERT (ret == 0, "pre_store failed (%d) with %d clusters", ret, clusters);
  HEGEL_ASSERT (f.qm->cap_tables.dev_cap_size == ARRAY_SIZE (hpre_cap_query_info),
                "dev_cap_size %u", f.qm->cap_tables.dev_cap_size);
  HEGEL_ASSERT (hpre_get_clusters_num (f.qm) == clusters, "clusters_num %u, register says %d",
                hpre_get_clusters_num (f.qm), clusters);

  /* hpre_check_alg_support against the stored driver alg bitmap */
  {
    u32 drv = f.qm->cap_tables.dev_cap_table[HPRE_DRV_ALG_BITMAP].cap_val;
    u32 alg = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    HEGEL_ASSERT (hpre_check_alg_support (f.qm, alg) == ((alg & drv) != 0),
                  "check_alg_support(0x%x) with bitmap 0x%x", alg, drv);
    HEGEL_ASSERT (hpre_check_alg_support (f.qm, BIT (hegel_draw_int (tc, 0, 31))) ||
                  drv != UINT32_MAX, "full bitmap but a bit is unsupported");
  }

  /* hpre_create_qp: only HPRE_V2_ALG_TYPE / HPRE_V3_ECC_ALG_TYPE reach the QM */
  {
    int type = hegel_draw_int (tc, 0, 255);
    struct hisi_qp *qp;
    hm_alloc_qps_calls = 0;
    qp = hpre_create_qp ((u8)type);
    HEGEL_ASSERT (qp == NULL, "stub QM gave no queue but create_qp returned one");
    HEGEL_ASSERT (hm_alloc_qps_calls == ((type == HPRE_V2_ALG_TYPE ||
                                          type == HPRE_V3_ECC_ALG_TYPE) ? 1 : 0),
                  "create_qp(%d) asked the QM %d times", type, hm_alloc_qps_calls);
  }

  /* last, so the checks above are explored even while this one is red */
  for (i = 0; i < ARRAY_SIZE (pairs); i++) {
    const struct hisi_qm_cap_info *b = &hpre_basic_info[pairs[i].basic];
    const struct hisi_qm_cap_record *q = &f.qm->cap_tables.dev_cap_table[pairs[i].query];
    u32 used = hisi_qm_get_hw_info (f.qm, hpre_basic_info, (u32)pairs[i].basic, cap_ver);
    u32 stored = (q->cap_val >> b->shift) & b->mask;

    HEGEL_ASSERT (q->type == (u32)pairs[i].query, "dev_cap_table[%d].type %u", pairs[i].query,
                  q->type);
    HEGEL_ASSERT (b->offset == hpre_cap_query_info[pairs[i].query].offset,
                  "%s: register offsets differ (0x%x vs 0x%x)", pairs[i].what, b->offset,
                  hpre_cap_query_info[pairs[i].query].offset);
    HEGEL_ASSERT (used == stored,
                  "%s (reg 0x%x) on ver 0x%x cap_ver %u: driver uses 0x%x, cap table has 0x%x",
                  pairs[i].what, b->offset, ver, cap_ver, used, stored);
  }

  hm_fini (&f);
}

int
main (void)
{
  hegel_run_test_n (test_cap_tables, 1000);
  return 0;
}
