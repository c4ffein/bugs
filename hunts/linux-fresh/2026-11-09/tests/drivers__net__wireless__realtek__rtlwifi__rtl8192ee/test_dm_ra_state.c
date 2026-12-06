/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Rate-adaptive RSSI state (dm.c _rtl92ee_dm_ra_state_check, driven through
** rtl92ee_dm_refresh_rate_adaptive_mask on a linked station): three RSSI
** levels HIGH / MIDDLE / LOW with thresholds high = 50, low = 20 that move
** up by a 5-point gap when the current state is lower (hysteresis).
**
** Over any sequence of RSSI samples:
**   - after the first sample the state is HIGH, MIDDLE or LOW;
**   - the state is the one the thresholds of the PREVIOUS state give:
**     HIGH iff rssi > high', MIDDLE iff low' < rssi <= high', else LOW;
**   - no flapping: feeding the same RSSI again never changes the state;
**   - pre_ratr_state follows ratr_state after every change;
**   - the LDPC / lower-RTS-rate switch is on iff rssi < ldpc_thres (35). */
#include "dm_tu.h"

static u8 expected_state(u8 prev, long rssi)
{
  long hi = 50, lo = 20;

  if (prev == DM_RATR_STA_MIDDLE)
    hi += 5;
  else if (prev == DM_RATR_STA_LOW) {
    hi += 5;
    lo += 5;
  }
  if (rssi > hi) return DM_RATR_STA_HIGH;
  if (rssi > lo) return DM_RATR_STA_MIDDLE;
  return DM_RATR_STA_LOW;
}

static void test_ra_state_sequence(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rate_adaptive *ra = &rtlpriv->ra;
  int steps = hegel_draw_int(tc, 1, 30);
  int s;
  char note[96];

  rtlpriv->rtlhal.state = _HAL_STATE_START;
  rtlpriv->mac80211.link_state = MAC80211_LINKED;
  rtlpriv->mac80211.opmode = NL80211_IFTYPE_STATION;
  rtlpriv->dm.dm_type = DM_TYPE_BYDRIVER;
  rtl92ee_dm_init_rate_adaptive_mask(hw);
  HEGEL_ASSERT(rtlpriv->dm.useramask, "driver-type DM without useramask");
  for (s = 0; s < steps; s++) {
    u8 prev = ra->ratr_state, want;
    long rssi = hegel_draw_int(tc, 0, 100);

    snprintf(note, sizeof note, "step %d: rssi %ld (state %u)", s, rssi, prev);
    hegel_note(tc, note);
    rtlpriv->dm.undec_sm_pwdb = rssi;
    rtl92ee_dm_refresh_rate_adaptive_mask(hw);
    want = expected_state(prev, rssi);
    HEGEL_ASSERT(ra->ratr_state == want, "state %u -> %u for rssi %ld, thresholds give %u",
                 prev, ra->ratr_state, rssi, want);
    HEGEL_ASSERT(ra->pre_ratr_state == ra->ratr_state, "pre_ratr_state %u, state %u",
                 ra->pre_ratr_state, ra->ratr_state);
    HEGEL_ASSERT(ra->use_ldpc == (rssi < ra->ldpc_thres) &&
                 ra->lower_rts_rate == (rssi < ra->ldpc_thres),
                 "rssi %ld: use_ldpc %d lower_rts %d (threshold %u)", rssi, ra->use_ldpc,
                 ra->lower_rts_rate, ra->ldpc_thres);
    /* same sample again: no change */
    prev = ra->ratr_state;
    rtl92ee_dm_refresh_rate_adaptive_mask(hw);
    HEGEL_ASSERT(ra->ratr_state == prev, "rssi %ld repeated: state flapped %u -> %u", rssi,
                 prev, ra->ratr_state);
  }
  rh_free(hw);
}

int main(void)
{
  return hegel_run_test_result_n(test_ra_state_sequence, 800);
}
