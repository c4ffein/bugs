/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The RAS / error callbacks of hpre_err_ini against a register model.
**
** After hpre_err_info_init (masks from hpre_basic_info via hisi_qm_get_hw_info; drawn
** capability registers when cap_ver != 0):
**  - hpre_hw_error_enable: SOURCE_INT = all ones, CE/NFE/FE_ENB = dev_err ce/nfe/fe,
**    INT_MASK = ~(ce|nfe|fe), AM_OOO_SHUTDOWN_ENB bit 0 set (other bits kept), and
**    OOO_SHUTDOWN_SEL = shutdown_mask on ver > V2 only (untouched on V2);
**  - hpre_hw_error_disable: INT_MASK all ones, AM_OOO bit 0 clear, OOO_SEL = 0 (ver > V2);
**  - hpre_disable_axi_error then hpre_enable_axi_error restores INT_MASK / OOO_SEL to what
**    hw_error_enable set; while disabled, AXI error bits are masked and no other enabled
**    error is;
**  - hpre_get_err_result(status): NEED_RESET iff status & reset_mask (then NFE_ENB =
**    nfe & ~status, source not cleared), else RECOVERED with SOURCE_INT = status (when
**    nonzero) and NFE/CE_ENB restored; is_dev_ecc_mbit set iff status & ecc_2bits_mask;
**  - hpre_dev_is_abnormal(status) iff status & shutdown_mask;
**  - hpre_open_axi_master_ooo leaves AM_OOO bit 0 set and other bits as they were.
** Expected green. */
#include "main_harness.h"

static void
test_err_regs (hegel_testcase *tc)
{
  struct hm_fix f;
  struct hisi_qm_err_mask *de;
  char note[200];
  u32 ver = hm_draw_ver (tc);
  u32 cap_ver = (ver >= QM_HW_V3 && hegel_draw_bool (tc)) ? 1u : 0u;
  u32 err_mask, am0, sel0, int_mask_en, sel_en, st;
  size_t i;
  enum acc_err_result res;

  hm_init (&f, ver, cap_ver);
  if (cap_ver)
    for (i = 0; i < ARRAY_SIZE (hpre_basic_info); i++)
      hm_set (&f, hpre_basic_info[i].offset, (u32)hegel_draw_u64 (tc, 0, UINT32_MAX));
  hpre_err_info_init (f.qm);
  de = &f.qm->err_info.dev_err;
  err_mask = de->ce | de->nfe | de->fe;
  snprintf (note, sizeof (note), "ver 0x%x cap_ver %u: ce 0x%x nfe 0x%x fe 0x%x reset 0x%x "
            "shutdown 0x%x", ver, cap_ver, de->ce, de->nfe, de->fe, de->reset_mask,
            de->shutdown_mask);
  hegel_note (tc, note);
  HEGEL_ASSERT (de->fe == HPRE_HAC_RAS_FE_ENABLE && de->ecc_2bits_mask ==
                (HPRE_CORE_ECC_2BIT_ERR | HPRE_OOO_ECC_2BIT_ERR), "fixed masks wrong");

  am0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  sel0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  hm_set (&f, HPRE_AM_OOO_SHUTDOWN_ENB, am0);
  hm_set (&f, HPRE_OOO_SHUTDOWN_SEL, sel0);

  /* enable */
  hpre_hw_error_enable (f.qm);
  int_mask_en = hm_reg (&f, HPRE_INT_MASK);
  sel_en = hm_reg (&f, HPRE_OOO_SHUTDOWN_SEL);
  HEGEL_ASSERT (hm_reg (&f, HPRE_HAC_SOURCE_INT) == 0xFFFFFFFFu, "source not cleared");
  HEGEL_ASSERT (hm_reg (&f, HPRE_RAS_CE_ENB) == de->ce && hm_reg (&f, HPRE_RAS_NFE_ENB) == de->nfe
                && hm_reg (&f, HPRE_RAS_FE_ENB) == de->fe, "RAS type registers wrong");
  HEGEL_ASSERT (int_mask_en == ~err_mask, "INT_MASK 0x%x, want 0x%x", int_mask_en, ~err_mask);
  HEGEL_ASSERT (hm_reg (&f, HPRE_AM_OOO_SHUTDOWN_ENB) == (am0 | HPRE_AM_OOO_SHUTDOWN_ENABLE),
                "AM_OOO 0x%x from 0x%x", hm_reg (&f, HPRE_AM_OOO_SHUTDOWN_ENB), am0);
  HEGEL_ASSERT (sel_en == (ver > QM_HW_V2 ? de->shutdown_mask : sel0),
                "OOO_SHUTDOWN_SEL 0x%x on ver 0x%x (shutdown mask 0x%x, before 0x%x)", sel_en,
                ver, de->shutdown_mask, sel0);

  /* AXI error disable / enable roundtrip */
  hpre_disable_axi_error (f.qm);
  {
    u32 m = hm_reg (&f, HPRE_INT_MASK);
    HEGEL_ASSERT ((m & (u32)HPRE_AXI_ERROR_MASK) == (u32)HPRE_AXI_ERROR_MASK,
                  "AXI errors not masked: INT_MASK 0x%x", m);
    HEGEL_ASSERT ((~m & err_mask) == (err_mask & ~(u32)HPRE_AXI_ERROR_MASK),
                  "non-AXI error masking changed: INT_MASK 0x%x, errors 0x%x", m, err_mask);
    if (ver > QM_HW_V2)
      HEGEL_ASSERT (hm_reg (&f, HPRE_OOO_SHUTDOWN_SEL) ==
                    (de->shutdown_mask & ~(u32)HPRE_AXI_ERROR_MASK), "OOO_SEL during AXI off");
  }
  hpre_enable_axi_error (f.qm);
  HEGEL_ASSERT (hm_reg (&f, HPRE_INT_MASK) == int_mask_en, "INT_MASK not restored: 0x%x vs 0x%x",
                hm_reg (&f, HPRE_INT_MASK), int_mask_en);
  HEGEL_ASSERT (hm_reg (&f, HPRE_OOO_SHUTDOWN_SEL) == sel_en, "OOO_SEL not restored");
  HEGEL_ASSERT ((hm_reg (&f, HPRE_HAC_SOURCE_INT) & (u32)HPRE_AXI_ERROR_MASK) ==
                (u32)HPRE_AXI_ERROR_MASK, "AXI source not cleared");

  /* error status handling */
  st = hegel_draw_int (tc, 0, 2) == 0 ? 0u : (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  if (hegel_draw_bool (tc))
    st &= 0x1FFFFFFu;                              /* only documented hpre_hw_errors bits */
  hm_set (&f, HPRE_INT_STATUS, st);
  hm_set (&f, HPRE_HAC_SOURCE_INT, 0);
  hm_set (&f, HPRE_RAS_NFE_ENB, 0xDEADBEEFu);
  hm_set (&f, HPRE_RAS_CE_ENB, 0xDEADBEEFu);
  f.qm->err_status.is_dev_ecc_mbit = 0;
  HEGEL_ASSERT (hpre_get_hw_err_status (f.qm) == st, "status read back wrong");
  HEGEL_ASSERT (hpre_dev_is_abnormal (f.qm) == ((st & de->shutdown_mask) != 0),
                "dev_is_abnormal(0x%x) with shutdown mask 0x%x", st, de->shutdown_mask);
  res = hpre_get_err_result (f.qm);
  HEGEL_ASSERT ((f.qm->err_status.is_dev_ecc_mbit != 0) == ((st & de->ecc_2bits_mask) != 0),
                "ecc mbit flag %u for status 0x%x", f.qm->err_status.is_dev_ecc_mbit, st);
  if (st & de->reset_mask) {
    HEGEL_ASSERT (res == ACC_ERR_NEED_RESET, "status 0x%x & reset 0x%x but result %d", st,
                  de->reset_mask, (int)res);
    HEGEL_ASSERT (hm_reg (&f, HPRE_RAS_NFE_ENB) == (de->nfe & ~st), "NFE_ENB 0x%x after reset",
                  hm_reg (&f, HPRE_RAS_NFE_ENB));
    HEGEL_ASSERT (hm_reg (&f, HPRE_HAC_SOURCE_INT) == 0, "source cleared before reset");
  } else {
    HEGEL_ASSERT (res == ACC_ERR_RECOVERED, "status 0x%x: result %d", st, (int)res);
    HEGEL_ASSERT (hm_reg (&f, HPRE_HAC_SOURCE_INT) == st, "SOURCE_INT 0x%x, status 0x%x",
                  hm_reg (&f, HPRE_HAC_SOURCE_INT), st);
    if (st)
      HEGEL_ASSERT (hm_reg (&f, HPRE_RAS_NFE_ENB) == de->nfe &&
                    hm_reg (&f, HPRE_RAS_CE_ENB) == de->ce, "error report not re-enabled");
  }

  /* disable */
  hpre_hw_error_disable (f.qm);
  HEGEL_ASSERT (hm_reg (&f, HPRE_INT_MASK) == 0xFFFFFFFFu, "INT_MASK not all ones");
  HEGEL_ASSERT (hm_reg (&f, HPRE_AM_OOO_SHUTDOWN_ENB) == (am0 & ~HPRE_AM_OOO_SHUTDOWN_ENABLE),
                "AM_OOO 0x%x after disable (from 0x%x)", hm_reg (&f, HPRE_AM_OOO_SHUTDOWN_ENB),
                am0);
  if (ver > QM_HW_V2)
    HEGEL_ASSERT (hm_reg (&f, HPRE_OOO_SHUTDOWN_SEL) == 0, "OOO_SEL not cleared");

  hpre_open_axi_master_ooo (f.qm);
  HEGEL_ASSERT (hm_reg (&f, HPRE_AM_OOO_SHUTDOWN_ENB) == (am0 | HPRE_AM_OOO_SHUTDOWN_ENABLE),
                "open_axi_master_ooo: AM_OOO 0x%x from 0x%x",
                hm_reg (&f, HPRE_AM_OOO_SHUTDOWN_ENB), am0);

  hm_fini (&f);
}

int
main (void)
{
  hegel_run_test_n (test_err_regs, 1000);
  return 0;
}
