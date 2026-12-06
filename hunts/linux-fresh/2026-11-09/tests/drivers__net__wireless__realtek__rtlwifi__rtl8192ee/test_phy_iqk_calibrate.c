/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: rtl92ee_phy_iq_calibrate() end to end, over the fake
** baseband.  The IQK "measurement" registers (0xe94 0xe9c 0xea4 0xeac 0xeb4
** 0xebc 0xec4 0xecc) are never written by the calibration, so presetting
** them fixes what every one of the three runs measures.  Three properties:
**
**   matrix_model    iqk_matrix[place(channel)] gets the row the model
**                   predicts: path A TX X/Y when 0xeac bit 28 is clear and
**                   0xe94 / 0xe9c fields are not the failure values 0x142 /
**                   0x42, path A RX when additionally 0xeac bit 27 is clear
**                   and 0xea4 / 0xeac fields are not 0x132 / 0x36, path B
**                   likewise with bits 31 / 30 and 0xeb4 0xebc 0xec4 0xecc;
**                   0 where a step failed; iqk_done set.
**   a_indep_of_b    path A's TX IQ-imbalance register 0xc80 does not depend
**                   on path B's measurement: two calibrations that differ
**                   only in path B's X (0xeb4) leave the same 0xc80.
**   recovery        rtl92ee_phy_iq_calibrate(hw, true) restores the nine
**                   IQ-imbalance registers to what the last calibration
**                   left (rtlphy->iqk_bb_backup). */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl8192ee/table.c"
#include "rtl_harness.h"
#include "extra_phy.h"

struct ph_iqk_in {
  u8 channel;
  u32 f_e94, f_e9c, f_ea4, f_eac, f_eb4, f_ebc, f_ec4, f_ecc;   /* 10-bit fields */
  bool b27, b28, b30, b31;                                       /* 0xeac flags */
  u32 low;                                                       /* noise outside fields */
  u32 c80, c88;
};

static u32 ph_field_reg(u32 f, u32 low)
{
  return ((f & 0x3FF) << 16) | (low & 0xFC00FFFFu);
}

static void ph_iqk_load(struct ieee80211_hw *hw, const struct ph_iqk_in *in)
{
  u32 eac = ph_field_reg(in->f_eac, 0) | ((u32)in->b27 << 27) | ((u32)in->b28 << 28) |
            ((u32)in->b30 << 30) | ((u32)in->b31 << 31) | (in->low & 0xFFFF);

  rtl_priv(hw)->phy.current_channel = in->channel;
  ph_bb_put(RTX_POWER_BEFORE_IQK_A, ph_field_reg(in->f_e94, in->low));
  ph_bb_put(RTX_POWER_AFTER_IQK_A, ph_field_reg(in->f_e9c, in->low));
  ph_bb_put(RRX_POWER_BEFORE_IQK_A_2, ph_field_reg(in->f_ea4, in->low));
  ph_bb_put(RRX_POWER_AFTER_IQK_A_2, eac);
  ph_bb_put(RTX_POWER_BEFORE_IQK_B, ph_field_reg(in->f_eb4, in->low));
  ph_bb_put(RTX_POWER_AFTER_IQK_B, ph_field_reg(in->f_ebc, in->low));
  ph_bb_put(RRX_POWER_BEFORE_IQK_B_2, ph_field_reg(in->f_ec4, in->low));
  ph_bb_put(RRX_POWER_AFTER_IQK_B_2, ph_field_reg(in->f_ecc, in->low));
  ph_bb_put(ROFDM0_XATXIQIMBALANCE, in->c80);
  ph_bb_put(ROFDM0_XBTXIQIMBALANCE, in->c88);
}

static u32 ph_draw_f(hegel_testcase *tc)
{
  return (u32)hegel_draw_int(tc, 0, 0x3FF);
}

/* Failure sentinels are rare under uniform draws: aim at them sometimes. */
static u32 ph_draw_f_or(hegel_testcase *tc, u32 sentinel)
{
  return hegel_draw_int(tc, 0, 3) == 0 ? sentinel : ph_draw_f(tc);
}

static void ph_iqk_draw(hegel_testcase *tc, struct ph_iqk_in *in)
{
  in->channel = (u8)hegel_draw_int(tc, 1, 14);
  in->f_e94 = ph_draw_f_or(tc, 0x142);
  in->f_e9c = ph_draw_f_or(tc, 0x42);
  in->f_ea4 = ph_draw_f_or(tc, 0x132);
  in->f_eac = ph_draw_f_or(tc, 0x36);
  in->f_eb4 = ph_draw_f_or(tc, 0x142);
  in->f_ebc = ph_draw_f_or(tc, 0x42);
  in->f_ec4 = ph_draw_f_or(tc, 0x132);
  in->f_ecc = ph_draw_f_or(tc, 0x36);
  in->b27 = hegel_draw_bool(tc);
  in->b28 = hegel_draw_bool(tc);
  in->b30 = hegel_draw_bool(tc);
  in->b31 = hegel_draw_bool(tc);
  in->low = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  in->c80 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  in->c88 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
}

static void ph_iqk_model(const struct ph_iqk_in *in, long row[8])
{
  bool a_tx = !in->b28 && in->f_e94 != 0x142 && in->f_e9c != 0x42;
  bool a_rx = a_tx && !in->b27 && in->f_ea4 != 0x132 && in->f_eac != 0x36;
  bool b_tx = !in->b31 && in->f_eb4 != 0x142 && in->f_ebc != 0x42;
  bool b_rx = b_tx && !in->b30 && in->f_ec4 != 0x132 && in->f_ecc != 0x36;

  memset(row, 0, 8 * sizeof row[0]);
  if (a_tx) {
    row[0] = in->f_e94;
    row[1] = in->f_e9c;
  }
  if (a_rx) {
    row[2] = in->f_ea4;
    row[3] = in->f_eac;
  }
  if (b_tx) {
    row[4] = in->f_eb4;
    row[5] = in->f_ebc;
  }
  if (b_rx) {
    row[6] = in->f_ec4;
    row[7] = in->f_ecc;
  }
}

/* ---- matrix_model ---- */

static void test_matrix_model(hegel_testcase *tc)
{
  struct ph_iqk_in in;
  struct ieee80211_hw *hw;
  struct rtl_phy *rtlphy;
  long want[8];
  u8 place;
  int i;
  char note[200];

  ph_iqk_draw(tc, &in);
  ph_iqk_model(&in, want);
  snprintf(note, sizeof note, "ch %u e94 %03x e9c %03x ea4 %03x eac %03x eb4 %03x ebc %03x "
           "ec4 %03x ecc %03x flags27/28/30/31 %d%d%d%d", in.channel, in.f_e94, in.f_e9c,
           in.f_ea4, in.f_eac, in.f_eb4, in.f_ebc, in.f_ec4, in.f_ecc, in.b27, in.b28, in.b30,
           in.b31);
  hegel_note(tc, note);

  hw = rh_new();
  rtlphy = &rtl_priv(hw)->phy;
  ph_iqk_load(hw, &in);
  rtl92ee_phy_iq_calibrate(hw, false);
  place = rtl92ee_get_rightchnlplace_for_iqk(in.channel);
  HEGEL_ASSERT(rtlphy->iqk_matrix[place].iqk_done, "iqk_matrix[%u] not marked done", place);
  for (i = 0; i < IQK_MATRIX_REG_NUM; i++)
    HEGEL_ASSERT(rtlphy->iqk_matrix[place].value[0][i] == want[i],
                 "iqk_matrix[%u][%d] = 0x%lx, model 0x%lx", place, i,
                 rtlphy->iqk_matrix[place].value[0][i], want[i]);
  rh_free(hw);
}

/* ---- a_indep_of_b ---- */

static u32 ph_iqk_c80_after(const struct ph_iqk_in *in)
{
  struct ieee80211_hw *hw = rh_new();
  u32 v;

  ph_iqk_load(hw, in);
  rtl92ee_phy_iq_calibrate(hw, false);
  v = ph_bb(ROFDM0_XATXIQIMBALANCE);
  rh_free(hw);
  return v;
}

static void test_a_indep_of_b(hegel_testcase *tc)
{
  struct ph_iqk_in in1, in2;
  u32 v1, v2;
  char note[160];

  ph_iqk_draw(tc, &in1);
  /* Path B's TX step must succeed, or its X is never used. */
  in1.b31 = false;
  if (in1.f_ebc == 0x42)
    in1.f_ebc ^= 1;
  if (in1.f_eb4 == 0x142)
    in1.f_eb4 ^= 1;
  in2 = in1;
  in2.f_eb4 = ph_draw_f(tc);
  hegel_assume(tc, in2.f_eb4 != 0x142 && in2.f_eb4 != in1.f_eb4);

  v1 = ph_iqk_c80_after(&in1);
  v2 = ph_iqk_c80_after(&in2);
  snprintf(note, sizeof note, "0xc80 before 0x%08x; X_B 0x%03x -> 0x%08x, X_B 0x%03x -> 0x%08x",
           in1.c80, in1.f_eb4, v1, in2.f_eb4, v2);
  hegel_note(tc, note);
  HEGEL_ASSERT(v1 == v2, "path A's 0xc80 depends on path B's X: 0x%08x vs 0x%08x", v1, v2);
}

/* ---- recovery ---- */

static const u32 ph_iqk_bb_regs[9] = {
  ROFDM0_XARXIQIMBALANCE, ROFDM0_XBRXIQIMBALANCE, ROFDM0_ECCATHRESHOLD,
  ROFDM0_AGCRSSITABLE, ROFDM0_XATXIQIMBALANCE, ROFDM0_XBTXIQIMBALANCE,
  ROFDM0_XCTXAFE, ROFDM0_XDTXAFE, ROFDM0_RXIQEXTANTA,
};

static void test_recovery(hegel_testcase *tc)
{
  struct ph_iqk_in in;
  struct ieee80211_hw *hw;
  u32 saved[9];
  int i;

  ph_iqk_draw(tc, &in);
  hw = rh_new();
  ph_iqk_load(hw, &in);
  rtl92ee_phy_iq_calibrate(hw, false);
  for (i = 0; i < 9; i++) {
    saved[i] = ph_bb(ph_iqk_bb_regs[i]);
    ph_bb_put(ph_iqk_bb_regs[i], (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu));
  }
  rtl92ee_phy_iq_calibrate(hw, true);
  for (i = 0; i < 9; i++)
    HEGEL_ASSERT(ph_bb(ph_iqk_bb_regs[i]) == saved[i],
                 "reg 0x%03x after recovery 0x%08x, calibration left 0x%08x",
                 ph_iqk_bb_regs[i], ph_bb(ph_iqk_bb_regs[i]), saved[i]);
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_matrix_model, 500);
  rc |= hegel_run_test_result_n(test_a_indep_of_b, 500);
  rc |= hegel_run_test_result_n(test_recovery, 500);
  return rc;
}
