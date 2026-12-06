/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee false-alarm statistics and dynamic primary CCA (dm.c).
**
** 1. test_false_alarm_counters: rtl92ee_dm_false_alarm_counter_statistics()
**    on arbitrary baseband counter registers: each counter is the 16-bit
**    half (or byte) of its register the comments name, cnt_ofdm_fail is the
**    sum of the six OFDM failure counters, cnt_all = OFDM failures + CCK
**    failures, cnt_cca_all = OFDM CCA + CCK CCA; and on return the counters
**    are released: hold bits (0xc00[31], 0xd00[31]) and reset bits
**    (0xc0c[31], 0xd00[27]) cleared, CCK reset fields 0xa2c[13:12] and
**    [15:14] left at 2 (counting).
** 2. test_primary_cca_sequence: rtl92ee_dm_dynamic_primary_cca_check() over
**    a sequence of ticks with drawn counters, link state, 20/40 MHz,
**    secondary-channel offset and AP mode: the MF state stays in
**    {USC_LSC, LSC, USC}, the baseband field 0xc6c[8:7] always equals the
**    recorded mf_state, AP mode forces USC_LSC, and once the interference
**    flag is set it is cleared again within MONITOR_TIME ticks that reach
**    the check (linked, 20 MHz, not AP: the others return before the
**    countdown, so the flag may outlive a link loss). */
#include "dm_tu.h"

#define BB(a) rh_bb[(a) / 4]

static void test_false_alarm_counters(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct false_alarm_statistics *fa = &rtlpriv->falsealm_cnt;
  u32 t1 = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 t2 = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 t3 = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 t4 = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 sc = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 lsb = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 msb = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 cca = (u32)hegel_draw_u64(tc, 0, 0xffffffff);
  u32 ofdm_fail, cck_fail, cck_cca;

  BB(DM_REG_OFDM_FA_TYPE1_11N) = t1;
  BB(DM_REG_OFDM_FA_TYPE2_11N) = t2;
  BB(DM_REG_OFDM_FA_TYPE3_11N) = t3;
  BB(DM_REG_OFDM_FA_TYPE4_11N) = t4;
  BB(DM_REG_SC_CNT_11N) = sc;
  BB(DM_REG_CCK_FA_LSB_11N) = lsb;
  BB(DM_REG_CCK_FA_MSB_11N) = msb;
  BB(DM_REG_CCK_CCA_CNT_11N) = cca;
  rtl92ee_dm_false_alarm_counter_statistics(hw);

  ofdm_fail = (t1 & 0xffff) + (t1 >> 16) + (t2 >> 16) + (t3 & 0xffff) + (t3 >> 16) +
              (t4 & 0xffff);
  cck_fail = (lsb & 0xff) + ((msb >> 24) << 8);
  cck_cca = ((cca & 0xff) << 8) | ((cca >> 8) & 0xff);
  HEGEL_ASSERT(fa->cnt_ofdm_cca == (t2 & 0xffff), "ofdm cca %u", fa->cnt_ofdm_cca);
  HEGEL_ASSERT(fa->cnt_ofdm_fail == ofdm_fail, "ofdm fail %u, sum of parts %u",
               fa->cnt_ofdm_fail, ofdm_fail);
  HEGEL_ASSERT(fa->cnt_cck_fail == cck_fail, "cck fail %u, expected %u", fa->cnt_cck_fail,
               cck_fail);
  HEGEL_ASSERT(fa->cnt_all == ofdm_fail + cck_fail, "cnt_all %u, expected %u", fa->cnt_all,
               ofdm_fail + cck_fail);
  HEGEL_ASSERT(fa->cnt_cck_cca == cck_cca, "cck cca %u, expected %u", fa->cnt_cck_cca, cck_cca);
  HEGEL_ASSERT(fa->cnt_cca_all == (t2 & 0xffff) + cck_cca, "cca all %u", fa->cnt_cca_all);
  HEGEL_ASSERT(fa->cnt_bw_lsc == (sc & 0xffff) && fa->cnt_bw_usc == (sc >> 16),
               "bw lsc/usc %u/%u from 0x%x", fa->cnt_bw_lsc, fa->cnt_bw_usc, sc);
  HEGEL_ASSERT(!(BB(DM_REG_OFDM_FA_HOLDC_11N) & BIT(31)), "OFDM counters left on hold");
  HEGEL_ASSERT(!(BB(DM_REG_OFDM_FA_RSTD_11N) & (BIT(31) | BIT(27))),
               "OFDM counters left in reset/hold (0xd00 = 0x%08x)", BB(DM_REG_OFDM_FA_RSTD_11N));
  HEGEL_ASSERT(!(BB(DM_REG_OFDM_FA_RSTC_11N) & BIT(31)), "OFDM counter reset left set");
  HEGEL_ASSERT(((BB(DM_REG_CCK_FA_RST_11N) >> 12) & 0xf) == 0xa,
               "CCK reset fields 0xa2c[15:12] = 0x%x, expected 0xa",
               (BB(DM_REG_CCK_FA_RST_11N) >> 12) & 0xf);
  rh_free(hw);
}

static void test_primary_cca_sequence(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct dynamic_primary_cca *p = &rtlpriv->primarycca;
  struct false_alarm_statistics *fa = &rtlpriv->falsealm_cnt;
  int steps = hegel_draw_int(tc, 1, 80);
  int s, since_flag = -1;
  char note[160];

  rtl92ee_dm_init_primary_cca_check(hw);
  for (s = 0; s < steps; s++) {
    int ap;
    hegel_start_span(tc, HEGEL_SPAN_LIST_ELEMENT);
    ap = hegel_draw_int(tc, 0, 9) == 0;
    rtlpriv->mac80211.opmode = ap ? NL80211_IFTYPE_AP : NL80211_IFTYPE_STATION;
    rtlpriv->mac80211.link_state = hegel_draw_int(tc, 0, 4) ? MAC80211_LINKED : MAC80211_NOLINK;
    rtlpriv->mac80211.bw_40 = (u8)(hegel_draw_int(tc, 0, 3) == 0);
    rtlpriv->mac80211.cur_40_prime_sc = (u8)hegel_draw_int(tc, 0, 2);
    fa->cnt_ofdm_cca = (u32)hegel_draw_int(tc, 0, 3000);
    fa->cnt_ofdm_fail = (u32)hegel_draw_int(tc, 0, 3000);
    fa->cnt_bw_usc = (u32)hegel_draw_int(tc, 0, 3000);
    fa->cnt_bw_lsc = (u32)hegel_draw_int(tc, 0, 3000);
    hegel_stop_span(tc, 0);
    snprintf(note, sizeof note,
             "tick %d: ap=%d linked=%d bw40=%u sc=%u cca=%u fa=%u usc=%u lsc=%u", s, ap,
             rtlpriv->mac80211.link_state == MAC80211_LINKED, rtlpriv->mac80211.bw_40,
             rtlpriv->mac80211.cur_40_prime_sc, fa->cnt_ofdm_cca, fa->cnt_ofdm_fail,
             fa->cnt_bw_usc, fa->cnt_bw_lsc);
    hegel_note(tc, note);
    rtl92ee_dm_dynamic_primary_cca_check(hw);

    HEGEL_ASSERT(p->mf_state == MF_USC_LSC || p->mf_state == MF_LSC || p->mf_state == MF_USC,
                 "mf_state %u", p->mf_state);
    HEGEL_ASSERT(((BB(DM_REG_L1SBD_PD_CH_11N) >> 7) & 3) == p->mf_state,
                 "0xc6c[8:7] = %u, mf_state %u", (BB(DM_REG_L1SBD_PD_CH_11N) >> 7) & 3,
                 p->mf_state);
    if (ap)
      HEGEL_ASSERT(p->mf_state == MF_USC_LSC, "AP mode with mf_state %u", p->mf_state);
    /* the countdown runs only on ticks that reach it: station mode, linked,
    ** 20 MHz */
    if (p->pricca_flag) {
      if (since_flag < 0)
        since_flag = 0;
      else if (!ap && rtlpriv->mac80211.link_state == MAC80211_LINKED &&
               !rtlpriv->mac80211.bw_40)
        since_flag++;
      HEGEL_ASSERT(since_flag < MONITOR_TIME, "primary-CCA flag still set %d ticks later",
                   since_flag);
    } else {
      since_flag = -1;
    }
  }
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_false_alarm_counters, 500);
  rc |= hegel_run_test_result_n(test_primary_cca_sequence, 800);
  return rc;
}
