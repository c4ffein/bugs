/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: the tx power index of a (path, rate, bandwidth, channel).
**
** txpower_index: _rtl92ee_get_txpower_index() starts from the efuse base
** of the channel (CCK base for CCK rates, HT40-1S base otherwise), adds the
** signed efuse differences (OFDM-1T for legacy OFDM, BW20/BW40 1S and 2S
** for MCS rates; hw.c sign-extends them from 4 bits, so -8..7) and the
** by-rate offset, and caps the result at MAX_POWER_INDEX (0x3f).
** Property: the result is that sum clamped to [0, 0x3f], computed in int.
** The by-rate offset is taken from the driver's own
** _rtl92ee_get_txpower_by_rate() so this test checks only the sum/clamp.
**
** txpower_level: rtl92ee_phy_get_txpower_level() reports the largest of
** the CCK (idx / 2 - 7) and OFDM / HT (idx / 2 - 8) dBm values. */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl8192ee/table.c"
#include "rtl_harness.h"
#include "extra_phy.h"

static void test_txpower_index(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_efuse *efuse = rtl_efuse(rtlpriv);
  struct rtl_phy *rtlphy = &rtlpriv->phy;
  enum radio_path path = (enum radio_path)hegel_draw_int(tc, RF90_PATH_A, RF90_PATH_B);
  u8 rate = ph_draw_rate(tc);
  u8 bw = (u8)hegel_draw_int(tc, HT_CHANNEL_WIDTH_20, HT_CHANNEL_WIDTH_80);
  u8 channel = (u8)(hegel_draw_bool(tc) ? hegel_draw_int(tc, 1, 14) : hegel_draw_int(tc, 0, 255));
  u8 idx = (channel >= 1 && channel <= 14) ? channel - 1 : 0;
  u32 byrate = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu) & 0x0F0F0F0Fu;
  int t, s, sum, want;
  u8 got, rd = 0;
  char note[200];

  efuse->txpwrlevel_cck[path][idx] = (u8)hegel_draw_int(tc, 0, 63);
  efuse->txpwrlevel_ht40_1s[path][idx] = (u8)hegel_draw_int(tc, 0, 63);
  efuse->txpwr_legacyhtdiff[path][TX_1S] = (s8)hegel_draw_int(tc, -8, 7);
  efuse->txpwr_ht20diff[path][TX_1S] = (s8)hegel_draw_int(tc, -8, 7);
  efuse->txpwr_ht20diff[path][TX_2S] = (s8)hegel_draw_int(tc, -8, 7);
  efuse->txpwr_ht40diff[path][TX_1S] = (s8)hegel_draw_int(tc, -8, 7);
  efuse->txpwr_ht40diff[path][TX_2S] = (s8)hegel_draw_int(tc, -8, 7);
  efuse->eeprom_regulatory = (u8)hegel_draw_int(tc, 0, 2);
  for (t = 0; t < TX_PWR_BY_RATE_NUM_RF; t++)
    for (s = 0; s < TX_PWR_BY_RATE_NUM_SECTION; s++)
      rtlphy->tx_power_by_rate_offset[BAND_ON_2_4G][path][t][s] = byrate;
  if (efuse->eeprom_regulatory != 2)
    rd = _rtl92ee_get_txpower_by_rate(hw, BAND_ON_2_4G, path, rate);

  /* The model, in int. */
  if (rate <= DESC92C_RATE11M)
    sum = efuse->txpwrlevel_cck[path][idx];
  else
    sum = efuse->txpwrlevel_ht40_1s[path][idx];
  if (rate >= DESC92C_RATE6M && rate <= DESC92C_RATE54M)
    sum += efuse->txpwr_legacyhtdiff[path][TX_1S];
  if (bw == HT_CHANNEL_WIDTH_20) {
    if (rate >= DESC92C_RATEMCS0)
      sum += efuse->txpwr_ht20diff[path][TX_1S];
    if (rate >= DESC92C_RATEMCS8)
      sum += efuse->txpwr_ht20diff[path][TX_2S];
  } else if (bw == HT_CHANNEL_WIDTH_20_40) {
    if (rate >= DESC92C_RATEMCS0)
      sum += efuse->txpwr_ht40diff[path][TX_1S];
    if (rate >= DESC92C_RATEMCS8)
      sum += efuse->txpwr_ht40diff[path][TX_2S];
  }
  sum += rd;
  want = sum < 0 ? 0 : (sum > MAX_POWER_INDEX ? MAX_POWER_INDEX : sum);

  snprintf(note, sizeof note, "path=%d rate=0x%02x bw=%u ch=%u regulatory=%u by-rate=%u sum=%d",
           path, rate, bw, channel, efuse->eeprom_regulatory, rd, sum);
  hegel_note(tc, note);

  got = _rtl92ee_get_txpower_index(hw, path, rate, bw, channel);
  HEGEL_ASSERT(got <= MAX_POWER_INDEX, "index 0x%02x above MAX_POWER_INDEX", got);
  HEGEL_ASSERT(got == want, "index %u, expected clamp(%d) = %d", got, sum, want);
  rh_free(hw);
}

static void test_txpower_level(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_phy *rtlphy = &rtl_priv(hw)->phy;
  long got = 0, want, ofdm;

  rtlphy->cur_cck_txpwridx = (u8)hegel_draw_int(tc, 0, 255);
  rtlphy->cur_ofdm24g_txpwridx = (u8)hegel_draw_int(tc, 0, 255);
  want = rtlphy->cur_cck_txpwridx / 2 - 7;
  ofdm = rtlphy->cur_ofdm24g_txpwridx / 2 - 8;
  if (ofdm > want)
    want = ofdm;
  rtl92ee_phy_get_txpower_level(hw, &got);
  HEGEL_ASSERT(got == want, "cck %u ofdm %u: level %ld, expected %ld",
               rtlphy->cur_cck_txpwridx, rtlphy->cur_ofdm24g_txpwridx, got, want);
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_txpower_index, 1000);
  rc |= hegel_run_test_result_n(test_txpower_level, 500);
  return rc;
}
