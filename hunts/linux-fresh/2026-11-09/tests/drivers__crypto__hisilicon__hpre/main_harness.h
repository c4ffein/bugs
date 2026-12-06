/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/crypto/hisilicon/hpre/hpre_main.c (tests named test_main_*.c).
**
** The kernel file is #included straight from the checkout (its static functions are
** reachable), against the stand-in headers in shim_main/ (hpre_main_kshim.h) and the
** REAL include/linux/hisi_acc_qm.h.  The QM library (drivers/crypto/hisilicon/qm.c) and
** hpre_crypto.c are not compiled: their functions are stubs below, except
** hisi_qm_get_hw_info / hisi_qm_get_cap_value, which reproduce qm.c's version switch
** (V1 -> v1_val, V2 -> v2_val, later -> v3_val unless cap_ver != 0, then the register).
**
** Fixture: a struct hpre on the heap, a PF pci_dev, and an MMIO window of HM_MMIO_SIZE bytes
** (malloc'd exactly, so ASan reports any access beyond the last HPRE cluster). */
#ifndef HPRE_MAIN_HARNESS_H
#define HPRE_MAIN_HARNESS_H

#include "hegel_c.h"
#include <hpre_main_kshim.h>
#include "drivers/crypto/hisilicon/hpre/hpre_main.c"

/* MMIO window: up to the end of cluster HPRE_CLUSTERS_NUM_MAX-1's 4 KiB block. */
#define HM_MMIO_SIZE ((size_t)HPRE_CLSTR_BASE + (size_t)HPRE_CLUSTERS_NUM_MAX * HPRE_CLSTR_ADDR_INTRVL)

/* ---- QM library stubs ---- */
static int hm_dfx_access_ret;
static int hm_alloc_qps_calls;
static int hm_debug_regs_clear_calls;

u32
hisi_qm_get_hw_info (struct hisi_qm *qm, const struct hisi_qm_cap_info *info_table, u32 index,
                     bool is_read)
{
  u32 val;

  switch (qm->ver) {
  case QM_HW_V1:
    return info_table[index].v1_val;
  case QM_HW_V2:
    return info_table[index].v2_val;
  default:
    if (!is_read)
      return info_table[index].v3_val;
    val = readl (qm->io_base + info_table[index].offset);
    return (val >> info_table[index].shift) & info_table[index].mask;
  }
}

u32
hisi_qm_get_cap_value (struct hisi_qm *qm, const struct hisi_qm_cap_query_info *info_table,
                       u32 index, bool is_read)
{
  switch (qm->ver) {
  case QM_HW_V1:
    return info_table[index].v1_val;
  case QM_HW_V2:
    return info_table[index].v2_val;
  default:
    if (!is_read)
      return info_table[index].v3_val;
    return readl (qm->io_base + info_table[index].offset);
  }
}

int hisi_qm_get_dfx_access (struct hisi_qm *qm) { (void)qm; return hm_dfx_access_ret; }
void hisi_qm_put_dfx_access (struct hisi_qm *qm) { (void)qm; }

void
hisi_qm_regs_dump (struct seq_file *s, struct debugfs_regset32 *regset)
{
  int i;
  for (i = 0; i < regset->nregs; i++)
    seq_printf (s, "%s= 0x%08x\n", regset->regs[i].name,
                readl (regset->base + regset->regs[i].offset));
}

void
hisi_qm_acc_diff_regs_dump (struct hisi_qm *qm, struct seq_file *s,
                            struct dfx_diff_registers *dregs, u32 regs_len)
{
  (void)qm; (void)s; (void)dregs; (void)regs_len;
}

int
hisi_qm_alloc_qps_node (struct hisi_qm_list *qm_list, int qp_num, u8 *alg_type, int node,
                        struct hisi_qp **qps)
{
  (void)qm_list; (void)qp_num; (void)alg_type; (void)node; (void)qps;
  hm_alloc_qps_calls++;
  return -ENODEV;
}

int
hisi_qm_q_num_set (const char *val, const struct kernel_param *kp, unsigned int device)
{
  (void)device;
  return param_set_int (val, kp);
}

void hisi_qm_debug_regs_clear (struct hisi_qm *qm) { (void)qm; hm_debug_regs_clear_calls++; }
int hisi_qm_regs_debugfs_init (struct hisi_qm *qm, struct dfx_diff_registers *dregs, u32 reg_len)
{ (void)qm; (void)dregs; (void)reg_len; return 0; }
void hisi_qm_regs_debugfs_uninit (struct hisi_qm *qm, u32 reg_len) { (void)qm; (void)reg_len; }
void hisi_qm_debug_init (struct hisi_qm *qm) { (void)qm; }
int hisi_qm_init (struct hisi_qm *qm) { (void)qm; return 0; }
void hisi_qm_uninit (struct hisi_qm *qm) { (void)qm; }
int hisi_qm_set_algs (struct hisi_qm *qm, u64 alg_msk, const struct qm_dev_alg *dev_algs,
                      u32 dev_algs_size)
{ (void)qm; (void)alg_msk; (void)dev_algs; (void)dev_algs_size; return 0; }
void hisi_qm_dev_err_init (struct hisi_qm *qm) { (void)qm; }
void hisi_qm_dev_err_uninit (struct hisi_qm *qm) { (void)qm; }
int hisi_qm_start (struct hisi_qm *qm) { (void)qm; return 0; }
int hisi_qm_stop (struct hisi_qm *qm, enum qm_stop_reason r) { (void)qm; (void)r; return 0; }
int hisi_qm_alg_register (struct hisi_qm *qm, struct hisi_qm_list *qm_list, int guard)
{ (void)qm; (void)qm_list; (void)guard; return 0; }
void hisi_qm_alg_unregister (struct hisi_qm *qm, struct hisi_qm_list *qm_list, int guard)
{ (void)qm; (void)qm_list; (void)guard; }
int hisi_qm_register_uacce (struct hisi_qm *qm) { (void)qm; return 0; }
int hisi_qm_sriov_enable (struct pci_dev *pdev, int max_vfs) { (void)pdev; return max_vfs; }
int hisi_qm_sriov_disable (struct pci_dev *pdev, bool is_frozen) { (void)pdev; (void)is_frozen; return 0; }
int hisi_qm_sriov_configure (struct pci_dev *pdev, int num_vfs) { (void)pdev; return num_vfs; }
void hisi_qm_pm_init (struct hisi_qm *qm) { (void)qm; }
void hisi_qm_pm_uninit (struct hisi_qm *qm) { (void)qm; }
void hisi_qm_wait_task_finish (struct hisi_qm *qm, struct hisi_qm_list *qm_list) { (void)qm; (void)qm_list; }
int hisi_qm_suspend (struct device *dev) { (void)dev; return 0; }
int hisi_qm_resume (struct device *dev) { (void)dev; return 0; }
pci_ers_result_t hisi_qm_dev_err_detected (struct pci_dev *pdev, pci_channel_state_t state)
{ (void)pdev; (void)state; return 0; }
pci_ers_result_t hisi_qm_dev_slot_reset (struct pci_dev *pdev) { (void)pdev; return 0; }
void hisi_qm_reset_prepare (struct pci_dev *pdev) { (void)pdev; }
void hisi_qm_reset_done (struct pci_dev *pdev) { (void)pdev; }
void hisi_qm_dev_shutdown (struct pci_dev *pdev) { (void)pdev; }

/* hpre_crypto.c */
int hpre_algs_register (struct hisi_qm *qm) { (void)qm; return 0; }
void hpre_algs_unregister (struct hisi_qm *qm) { (void)qm; }

/* ---- fixture ---- */
struct hm_fix {
  struct hpre *hpre;
  struct hisi_qm *qm;
  struct pci_dev pdev;
  u8 *mmio;
};

static inline u32
hm_reg (struct hm_fix *f, u32 off)
{
  u32 v;
  memcpy (&v, f->mmio + off, 4);
  return v;
}

static inline void
hm_set (struct hm_fix *f, u32 off, u32 v)
{
  memcpy (f->mmio + off, &v, 4);
}

/* Fresh device: PF, given hw version and capability version (0 = use the table defaults,
** nonzero = read capability registers). Registers all zero, nothing initialised. */
static inline void
hm_init (struct hm_fix *f, u32 ver, u32 cap_ver)
{
  kshim_reset_all ();
  hm_dfx_access_ret = 0;
  hm_alloc_qps_calls = 0;
  hm_debug_regs_clear_calls = 0;
  memset (f, 0, sizeof (*f));
  f->hpre = calloc (1, sizeof (*f->hpre));
  f->mmio = calloc (1, HM_MMIO_SIZE);
  if (!f->hpre || !f->mmio) {
    hegel_health_fail ("hpre harness: out of memory");
    return;
  }
  kshim_mmio_attach (f->mmio, HM_MMIO_SIZE);
  f->qm = &f->hpre->qm;
  f->pdev.device = PCI_DEVICE_ID_HUAWEI_HPRE_PF;
  f->pdev.vendor = PCI_VENDOR_ID_HUAWEI;
  f->pdev.revision = (u8)ver;
  f->pdev.driver_data = f->qm;
  f->qm->pdev = &f->pdev;
  f->qm->io_base = f->mmio;
  f->qm->ver = (enum qm_hw_ver)ver;
  f->qm->cap_ver = cap_ver;
  f->qm->fun_type = QM_HW_PF;
  f->qm->dev_name = hpre_name;
}

static inline void
hm_fini (struct hm_fix *f)
{
  kshim_devm_release ();
  if (f->qm && f->qm->debug.last_words) {
    free (f->qm->debug.last_words);
    f->qm->debug.last_words = NULL;
  }
  free (f->mmio);
  free (f->hpre);
  f->mmio = NULL;
  f->hpre = NULL;
  f->qm = NULL;
  kshim_mmio.base = NULL;
}

/* Draw a hardware version the driver accepts (V1 is rejected by hpre_qm_init). */
static inline u32
hm_draw_ver (hegel_testcase *tc)
{
  static const u32 vers[] = { QM_HW_V2, QM_HW_V3, QM_HW_V4, QM_HW_V5 };
  return vers[hegel_draw_int (tc, 0, 3)];
}

/* Find the n-th (0-based) created debugfs file called `name`, or NULL. */
static inline struct dentry *
hm_find_file (const char *name, int nth)
{
  int i;
  for (i = 0; i < kshim_ndentry; i++) {
    if (!kshim_dentry[i].is_dir && strcmp (kshim_dentry[i].name, name) == 0) {
      if (nth == 0)
        return &kshim_dentry[i];
      nth--;
    }
  }
  return NULL;
}

static inline int
hm_count_files (const char *name)
{
  int i, n = 0;
  for (i = 0; i < kshim_ndentry; i++)
    if (!kshim_dentry[i].is_dir && strcmp (kshim_dentry[i].name, name) == 0)
      n++;
  return n;
}

#endif /* HPRE_MAIN_HARNESS_H */
