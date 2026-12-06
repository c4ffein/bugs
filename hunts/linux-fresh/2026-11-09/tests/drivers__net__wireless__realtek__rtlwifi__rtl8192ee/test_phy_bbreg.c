/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: masked register access, three properties.
**
**   bb_model        rtl92ee_phy_set_bb_reg(addr, mask, data) with data that
**                   fits the field replaces exactly the mask bits of the
**                   32-bit register (one dword write), and
**                   rtl92ee_phy_query_bb_reg(addr, mask) reads data back.
**   bb_field_iqk    the same accessor as the driver installs it
**                   (cfg->ops->set_bbreg), driven by
**                   _rtl92ee_phy_path_a_fill_iqk_matrix(): writing the 10-bit
**                   TX X field (mask 0x3ff) and the 6-bit Y field (mask
**                   0x3f0000) of 0xc80 must not change 0xc80's other bits
**                   (the old X in bits 22..31 above all).  The fill passes
**                   (X * oldX) >> 8, which can be wider than 10 bits, and
**                   set_bb_reg does not mask data to the field.
**   rf_serial       rtl92ee_phy_set_rf_reg() / query_rf_reg() over the
**                   3-wire LSSI interface: the LSSI word written to
**                   0x840 / 0x844 is (addr & 0xff) << 20 | new 20-bit value,
**                   where a masked write merges into what the readback
**                   register (0x8a0/0x8a4, or the PI ones 0x8b8/0x8bc when
**                   HSSI parameter 1 bit 8 is set) returned; a read leaves
**                   the address in HSSI parameter 2 bits 23..30 with the
**                   read edge set, and returns the masked readback field. */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl8192ee/table.c"
#include "rtl_harness.h"
#include "extra_phy.h"

/* ---- bb_model ---- */

static void test_bb_model(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  u32 addr = 0x800 + 4 * (u32)hegel_draw_int(tc, 0, 0x1FF);
  u32 mask = hegel_draw_int(tc, 0, 3) == 0 ? MASKDWORD : ph_draw_mask(tc, 32);
  u32 data = ph_draw_field(tc, mask);
  u32 old = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 want, got;

  ph_mac32_put(addr, old);
  rh_nwlog = 0;
  rtl92ee_phy_set_bb_reg(hw, addr, mask, data);
  want = mask == MASKDWORD ? data : ((old & ~mask) | (data << ph_shift(mask)));
  HEGEL_ASSERT(ph_mac32(addr) == want, "set(0x%03x, mask 0x%08x, 0x%x) on 0x%08x gave 0x%08x, "
               "expected 0x%08x", addr, mask, data, old, ph_mac32(addr), want);
  HEGEL_ASSERT(rh_nwlog == 1 && rh_wlog[0].addr == addr && rh_wlog[0].width == 4,
               "set_bb_reg made %d writes (first at 0x%x, width %u)", rh_nwlog,
               rh_wlog[0].addr, rh_wlog[0].width);
  got = rtl92ee_phy_query_bb_reg(hw, addr, mask);
  HEGEL_ASSERT(got == data, "query(0x%03x, mask 0x%08x) = 0x%x, wrote 0x%x", addr, mask, got,
               data);
  rh_free(hw);
}

/* ---- bb_field_iqk ---- */

static void test_bb_field_iqk(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rh_adapter *a = rh_adapter_of(hw);
  long result[4][8];
  bool txonly = hegel_draw_bool(tc);
  u32 c80 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 after, changed;
  int i;
  char note[160];

  a->ops.set_bbreg = rtl92ee_phy_set_bb_reg;
  a->ops.get_bbreg = rtl92ee_phy_query_bb_reg;
  memset(result, 0, sizeof result);
  for (i = 0; i < 8; i++)
    result[0][i] = hegel_draw_int(tc, 0, 0x3FF);
  ph_mac32_put(ROFDM0_XATXIQIMBALANCE, c80);
  snprintf(note, sizeof note, "0xc80=0x%08x (old X 0x%03x) X=0x%03lx Y=0x%03lx", c80,
           (c80 >> 22) & 0x3FF, result[0][0], result[0][1]);
  hegel_note(tc, note);

  _rtl92ee_phy_path_a_fill_iqk_matrix(hw, true, result, 0, txonly);
  after = ph_mac32(ROFDM0_XATXIQIMBALANCE);
  changed = (after ^ c80) & ~(0x3FFu | 0x003F0000u);
  HEGEL_ASSERT(changed == 0, "0xc80 0x%08x -> 0x%08x: bits 0x%08x outside the X/Y fields "
               "changed", c80, after, changed);
  rh_free(hw);
}

/* ---- rf_serial ---- */

static void test_rf_serial(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  enum radio_path path = (enum radio_path)hegel_draw_int(tc, RF90_PATH_A, RF90_PATH_B);
  u32 addr = (u32)hegel_draw_int(tc, 0, 0x3FF);
  u32 mask = ph_draw_mask(tc, 20);
  u32 data = ph_draw_field(tc, mask);
  bool pi = hegel_draw_bool(tc);
  u32 rb = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 rbpi = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 para1 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 para2a = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 para2b = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 reg_para1 = path == RF90_PATH_A ? RFPGA0_XA_HSSIPARAMETER1 : RFPGA0_XB_HSSIPARAMETER1;
  u32 reg_para2 = path == RF90_PATH_A ? RFPGA0_XA_HSSIPARAMETER2 : RFPGA0_XB_HSSIPARAMETER2;
  u32 reg_lssi = path == RF90_PATH_A ? RFPGA0_XA_LSSIPARAMETER : RFPGA0_XB_LSSIPARAMETER;
  u32 reg_rb = path == RF90_PATH_A ? RFPGA0_XA_LSSIREADBACK : RFPGA0_XB_LSSIREADBACK;
  u32 reg_rbpi = path == RF90_PATH_A ? TRANSCEIVEA_HSPI_READBACK : TRANSCEIVEB_HSPI_READBACK;
  u32 r, newval, want, got, p2;
  char note[160];

  phy_init_bb_rf_register_def(hw);
  para1 = pi ? (para1 | BIT(8)) : (para1 & ~(u32)BIT(8));
  ph_bb_put(reg_para1, para1);
  ph_bb_put(RFPGA0_XA_HSSIPARAMETER2, para2a);
  ph_bb_put(RFPGA0_XB_HSSIPARAMETER2, para2b);
  ph_bb_put(reg_rb, rb);
  ph_bb_put(reg_rbpi, rbpi);
  r = (pi ? rbpi : rb) & BLSSIREADBACKDATA;
  snprintf(note, sizeof note, "path %d addr 0x%x mask 0x%05x data 0x%x pi %d readback 0x%05x",
           path, addr, mask, data, pi, r);
  hegel_note(tc, note);

  rtl92ee_phy_set_rf_reg(hw, path, addr, mask, data);
  newval = mask == RFREG_OFFSET_MASK ? data : ((r & ~mask) | (data << ph_shift(mask)));
  want = (((addr & 0xFF) << 20) | (newval & 0xFFFFF)) & 0x0FFFFFFF;
  HEGEL_ASSERT(ph_bb(reg_lssi) == want, "LSSI word 0x%08x, expected 0x%08x", ph_bb(reg_lssi),
               want);

  got = rtl92ee_phy_query_rf_reg(hw, path, addr, mask);
  HEGEL_ASSERT(got == ((r & mask) >> ph_shift(mask)), "query = 0x%x, readback field 0x%x", got,
               (r & mask) >> ph_shift(mask));
  p2 = ph_bb(reg_para2);
  HEGEL_ASSERT(((p2 & BLSSIREADADDRESS) >> 23) == (addr & 0xFF) && (p2 & BLSSIREADEDGE),
               "HSSI para2 0x%08x after reading address 0x%x", p2, addr & 0xFF);
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_bb_model, 1000);
  rc |= hegel_run_test_result_n(test_bb_field_iqk, 1000);
  rc |= hegel_run_test_result_n(test_rf_serial, 1000);
  return rc;
}
