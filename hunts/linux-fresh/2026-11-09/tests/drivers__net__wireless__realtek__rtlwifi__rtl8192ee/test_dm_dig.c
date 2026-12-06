/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee DIG (dynamic initial gain, dm.c) and the CCK packet-detection
** threshold, driven by sequences of watchdog ticks.
**
** 1. test_dig_invariants: from a DIG table set up by rtl_dm_diginit with an
**    initial gain in the DIG range, any sequence of ticks (link up/down,
**    min RSSI, false-alarm count, beacon count, single/multi entry) keeps:
**    rx_gain_min <= rx_gain_max, rx_gain_min <= IGI <= rx_gain_max,
**    DM_DIG_MIN <= IGI <= 0x5a (the code's dm_dig_max), and the IGI the
**    table records is the one in the baseband (ROFDM0_X[AB]AGCCORE1[6:0]).
** 2. test_dig_first_step_from_register: rtl92ee_dm_init() takes the initial
**    gain from the IGI register (7 bits); the first tick moves it by its
**    false-alarm step (+4 / +2 / -2 / 0, computed in integers) and then
**    clamps it into [rx_gain_min, rx_gain_max].  The code does the step in
**    a u8, so a register IGI below 2 wraps on "-2" and clamps to the TOP of
**    the window instead of the bottom.
** 3. test_cck_pd_monotone: rtl92ee_dm_cck_packet_detection_thresh(): the
**    CCK CCA threshold is non-decreasing in the min RSSI (same link state
**    and CCK false alarms), and the threshold register holds the table's
**    current value afterwards. */
#include "dm_tu.h"

static void set_igi_reg(u32 igi)
{
  rh_bb[ROFDM0_XAAGCCORE1 / 4] = (rh_bb[ROFDM0_XAAGCCORE1 / 4] & ~0x7fu) | (igi & 0x7f);
  rh_bb[ROFDM0_XBAGCCORE1 / 4] = (rh_bb[ROFDM0_XBAGCCORE1 / 4] & ~0x7fu) | (igi & 0x7f);
}

static void draw_tick(hegel_testcase *tc, struct rtl_priv *rtlpriv, char *note, size_t n)
{
  struct dig_t *dig = &rtlpriv->dm_digtable;
  int linked = hegel_draw_bool(tc);

  rtlpriv->mac80211.link_state = linked ? MAC80211_LINKED : MAC80211_NOLINK;
  dig->rssi_val_min = (u8)hegel_draw_int(tc, 0, 100);
  rtlpriv->dm.one_entry_only = hegel_draw_bool(tc);
  rtlpriv->falsealm_cnt.cnt_all = (u32)hegel_draw_int(tc, 0, 20000);
  rtlpriv->dm.dbginfo.num_qry_beacon_pkt = (u16)hegel_draw_int(tc, 0, 10);
  snprintf(note, n, "tick: linked=%d rssi_min=%u one_entry=%d fa=%u beacons=%u (igi before %u)",
           linked, dig->rssi_val_min, rtlpriv->dm.one_entry_only,
           rtlpriv->falsealm_cnt.cnt_all, rtlpriv->dm.dbginfo.num_qry_beacon_pkt,
           dig->cur_igvalue);
}

static void test_dig_invariants(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct dig_t *dig = &rtlpriv->dm_digtable;
  u32 igi = (u32)hegel_draw_int(tc, DM_DIG_MIN, 0x5a);
  int steps = hegel_draw_int(tc, 1, 40);
  int s;
  char note[200];

  rtlpriv->phy.rf_type = hegel_draw_bool(tc) ? RF_1T1R : RF_2T2R;
  set_igi_reg(igi);
  rtl_dm_diginit(hw, igi);
  for (s = 0; s < steps; s++) {
    hegel_start_span(tc, HEGEL_SPAN_LIST_ELEMENT);
    draw_tick(tc, rtlpriv, note, sizeof note);
    hegel_stop_span(tc, 0);
    hegel_note(tc, note);
    rtl92ee_dm_dig(hw);
    HEGEL_ASSERT(dig->rx_gain_min <= dig->rx_gain_max, "step %d: rx_gain_min %u > max %u", s,
                 dig->rx_gain_min, dig->rx_gain_max);
    HEGEL_ASSERT(dig->cur_igvalue >= dig->rx_gain_min && dig->cur_igvalue <= dig->rx_gain_max,
                 "step %d: IGI 0x%x outside [0x%x, 0x%x]", s, dig->cur_igvalue,
                 dig->rx_gain_min, dig->rx_gain_max);
    HEGEL_ASSERT(dig->cur_igvalue >= DM_DIG_MIN && dig->cur_igvalue <= 0x5a,
                 "step %d: IGI 0x%x outside [DM_DIG_MIN, 0x5a]", s, dig->cur_igvalue);
    HEGEL_ASSERT((rh_bb[ROFDM0_XAAGCCORE1 / 4] & 0x7f) == dig->cur_igvalue,
                 "step %d: path A IGI register 0x%x, table 0x%x", s,
                 rh_bb[ROFDM0_XAAGCCORE1 / 4] & 0x7f, dig->cur_igvalue);
    if (rtlpriv->phy.rf_type != RF_1T1R)
      HEGEL_ASSERT((rh_bb[ROFDM0_XBAGCCORE1 / 4] & 0x7f) == dig->cur_igvalue,
                   "step %d: path B IGI register 0x%x, table 0x%x", s,
                   rh_bb[ROFDM0_XBAGCCORE1 / 4] & 0x7f, dig->cur_igvalue);
  }
  rh_free(hw);
}

static int clamp_int(int v, int lo, int hi)
{
  return v < lo ? lo : v > hi ? hi : v;
}

static void test_dig_first_step_from_register(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct dig_t *dig = &rtlpriv->dm_digtable;
  int reg = hegel_draw_int(tc, 0, 0x7f);
  u32 fa = (u32)hegel_draw_int(tc, 0, 20000);
  int step, want;
  char note[120];

  rtlpriv->phy.rf_type = RF_2T2R;
  rh_bb[DM_REG_IGI_A_11N / 4] = (u32)reg;
  set_igi_reg((u32)reg);
  rtl92ee_dm_init(hw);
  HEGEL_ASSERT(dig->cur_igvalue == (u32)reg, "dm_init took IGI 0x%x, register holds 0x%x",
               dig->cur_igvalue, reg);
  /* first tick, no link (so no first-disconnect), no beacons needed */
  rtlpriv->mac80211.link_state = MAC80211_NOLINK;
  rtlpriv->falsealm_cnt.cnt_all = fa;
  rtlpriv->dm.dbginfo.num_qry_beacon_pkt = 10;
  snprintf(note, sizeof note, "register IGI 0x%x, false alarms %u", reg, fa);
  hegel_note(tc, note);
  rtl92ee_dm_dig(hw);
  step = fa > 10000 ? 4 : fa > 8000 ? 2 : fa < 500 ? -2 : 0;
  want = clamp_int(reg + step, dig->rx_gain_min, dig->rx_gain_max);
  HEGEL_ASSERT((int)dig->cur_igvalue == want,
               "IGI 0x%x %+d -> 0x%x, expected clamp into [0x%x, 0x%x] = 0x%x", reg, step,
               dig->cur_igvalue, dig->rx_gain_min, dig->rx_gain_max, want);
  rh_free(hw);
}

static u8 cck_thresh_for(struct ieee80211_hw *hw, int linked, u8 rssi, u32 cck_fail)
{
  struct rtl_priv *rtlpriv = rtl_priv(hw);

  rtlpriv->mac80211.link_state = linked ? MAC80211_LINKED : MAC80211_NOLINK;
  rtlpriv->dm_digtable.rssi_val_min = rssi;
  rtlpriv->falsealm_cnt.cnt_cck_fail = cck_fail;
  rtl92ee_dm_cck_packet_detection_thresh(hw);
  return rtlpriv->dm_digtable.cur_cck_cca_thres;
}

static void test_cck_pd_monotone(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  int linked = hegel_draw_bool(tc);
  u8 r1 = (u8)hegel_draw_int(tc, 0, 100);
  u8 r2 = (u8)hegel_draw_int(tc, r1, 100);
  u32 fail = (u32)hegel_draw_int(tc, 0, 3000);
  u8 t1, t2;

  rtl_dm_diginit(hw, DM_DIG_MIN);
  rh_mac[DM_REG_CCK_CCA_11N] = rtlpriv->dm_digtable.cur_cck_cca_thres;
  t1 = cck_thresh_for(hw, linked, r1, fail);
  HEGEL_ASSERT(rh_mac[DM_REG_CCK_CCA_11N] == t1, "CCK CCA register 0x%x, table 0x%x",
               rh_mac[DM_REG_CCK_CCA_11N], t1);
  t2 = cck_thresh_for(hw, linked, r2, fail);
  HEGEL_ASSERT(rh_mac[DM_REG_CCK_CCA_11N] == t2, "CCK CCA register 0x%x, table 0x%x",
               rh_mac[DM_REG_CCK_CCA_11N], t2);
  HEGEL_ASSERT(t1 <= t2, "linked=%d fail=%u: rssi %u -> thresh 0x%x but rssi %u -> 0x%x",
               linked, fail, r1, t1, r2, t2);
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_dig_invariants, 800);
  rc |= hegel_run_test_result_n(test_dig_first_step_from_register, 500);
  rc |= hegel_run_test_result_n(test_cck_pd_monotone, 300);
  return rc;
}
