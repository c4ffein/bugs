/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: the tx-power-by-rate store (rtl_phy.tx_power_by_rate_offset
** and txpwr_by_rate_base_24g), four properties:
**
**   base_roundtrip  _rtl92ee_phy_set_txpower_by_rate_base() then
**                   _rtl92ee_phy_get_txpower_by_rate_base() gives the value
**                   back for a valid (2.4G band, path A..D, CCK..HT_MCS8_MCS15
**                   section, txnum); an invalid one changes nothing and
**                   reads 0.
**   convert_model   _phy_convert_txpower_dbm_to_relative_value() turns the
**                   bytes start..end of a word from BCD dBm into
**                   |dBm - base| and leaves the other bytes alone.
**   init_zeroes     _rtl92ee_phy_init_tx_power_by_rate() ("init") leaves
**                   every [band][rf][txnum][section] slot zero.
**   store_contract  _rtl92ee_store_tx_power_by_rate() files data under the
**                   section _rtl92ee_get_rate_section_index() gives the
**                   register (always < TX_PWR_BY_RATE_NUM_SECTION), touches
**                   exactly that slot, and ignores invalid band/path/txnum. */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl8192ee/table.c"
#include "rtl_harness.h"
#include "extra_phy.h"

/* ---- base_roundtrip ---- */

static void test_base_roundtrip(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_phy *rtlphy = &rtl_priv(hw)->phy;
  u8 band = (u8)hegel_draw_int(tc, BAND_ON_2_4G, BAND_ON_BOTH);
  u8 path = (u8)hegel_draw_int(tc, 0, 5);
  u8 section = (u8)hegel_draw_int(tc, 0, 6);
  u8 txnum = (u8)hegel_draw_int(tc, 0, 3);
  u8 value = (u8)hegel_draw_int(tc, 0, 255);
  u8 before[sizeof rtlphy->txpwr_by_rate_base_24g];
  bool valid = band == BAND_ON_2_4G && path <= RF90_PATH_D && section <= HT_MCS8_MCS15;
  u8 got;
  int i;

  for (i = 0; i < (int)sizeof before; i++)
    ((u8 *)rtlphy->txpwr_by_rate_base_24g)[i] = (u8)(i * 7 + 1);
  memcpy(before, rtlphy->txpwr_by_rate_base_24g, sizeof before);
  if (valid)
    before[(path * TX_PWR_BY_RATE_NUM_RF + txnum) * MAX_BASE_NUM_IN_PHY_REG_PG_24G + section] =
      value;

  _rtl92ee_phy_set_txpower_by_rate_base(hw, band, path, section, txnum, value);
  HEGEL_ASSERT(memcmp(before, rtlphy->txpwr_by_rate_base_24g, sizeof before) == 0,
               "set(band %u path %u section %u txnum %u) changed the wrong slots",
               band, path, section, txnum);
  got = _rtl92ee_phy_get_txpower_by_rate_base(hw, band, path, txnum, section);
  if (valid)
    HEGEL_ASSERT(got == value, "get after set: %u, set %u", got, value);
  else
    HEGEL_ASSERT(got == 0, "get of an invalid slot returned %u", got);
  rh_free(hw);
}

/* ---- convert_model ---- */

static void test_convert_model(hegel_testcase *tc)
{
  u32 data = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u8 start = (u8)hegel_draw_int(tc, 0, 4);
  u8 end = (u8)hegel_draw_int(tc, 0, 4);
  u8 base = (u8)hegel_draw_int(tc, 0, 255);
  u32 want = 0, got = data;
  int k;

  for (k = 0; k < 4; k++) {
    u32 b = (data >> (8 * k)) & 0xFF;
    u32 out = b;

    if (k >= start && k <= end) {
      u32 v = (b & 0xF) + ((b >> 4) & 0xF) * 10;

      out = (v > base ? v - base : base - v) & 0xFF;
    }
    want |= out << (8 * k);
  }
  _phy_convert_txpower_dbm_to_relative_value(&got, start, end, base);
  HEGEL_ASSERT(got == want, "convert(0x%08x, %u..%u, base %u) = 0x%08x, model 0x%08x",
               data, start, end, base, got, want);
}

/* ---- init_zeroes ---- */

static void test_init_zeroes(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_phy *rtlphy = &rtl_priv(hw)->phy;
  int n = hegel_draw_int(tc, 1, 4);
  int i, b, r, t, s;
  char note[96];

  for (i = 0; i < n; i++) {
    b = hegel_draw_int(tc, 0, TX_PWR_BY_RATE_NUM_BAND - 1);
    r = hegel_draw_int(tc, 0, TX_PWR_BY_RATE_NUM_RF - 1);
    t = hegel_draw_int(tc, 0, TX_PWR_BY_RATE_NUM_RF - 1);
    s = hegel_draw_int(tc, 0, TX_PWR_BY_RATE_NUM_SECTION - 1);
    rtlphy->tx_power_by_rate_offset[b][r][t][s] = (u32)hegel_draw_u64(tc, 1, 0xFFFFFFFFu);
    snprintf(note, sizeof note, "stale value at [%d][%d][%d][%d]", b, r, t, s);
    hegel_note(tc, note);
  }
  _rtl92ee_phy_init_tx_power_by_rate(hw);
  for (b = 0; b < TX_PWR_BY_RATE_NUM_BAND; b++)
    for (r = 0; r < TX_PWR_BY_RATE_NUM_RF; r++)
      for (t = 0; t < TX_PWR_BY_RATE_NUM_RF; t++)
        for (s = 0; s < TX_PWR_BY_RATE_NUM_SECTION; s++)
          HEGEL_ASSERT(rtlphy->tx_power_by_rate_offset[b][r][t][s] == 0,
                       "after init, [%d][%d][%d][%d] = 0x%08x", b, r, t, s,
                       rtlphy->tx_power_by_rate_offset[b][r][t][s]);
  rh_free(hw);
}

/* ---- store_contract ---- */

static const struct { u32 reg; u8 sec; } ph_named[] = {
  { RTXAGC_A_RATE18_06, 0 }, { RTXAGC_B_RATE18_06, 0 },
  { RTXAGC_A_RATE54_24, 1 }, { RTXAGC_B_RATE54_24, 1 },
  { RTXAGC_A_CCK1_MCS32, 2 }, { RTXAGC_B_CCK1_55_MCS32, 2 },
  { RTXAGC_B_CCK11_A_CCK2_11, 3 },
  { RTXAGC_A_MCS03_MCS00, 4 }, { RTXAGC_B_MCS03_MCS00, 4 },
  { RTXAGC_A_MCS07_MCS04, 5 }, { RTXAGC_B_MCS07_MCS04, 5 },
  { RTXAGC_A_MCS11_MCS08, 6 }, { RTXAGC_B_MCS11_MCS08, 6 },
  { RTXAGC_A_MCS15_MCS12, 7 }, { RTXAGC_B_MCS15_MCS12, 7 },
};

static u8 ph_model_section(u32 reg)
{
  u32 i, low;

  for (i = 0; i < ARRAY_SIZE(ph_named); i++)
    if (ph_named[i].reg == reg)
      return ph_named[i].sec;
  low = reg & 0xFFF;
  if (low >= 0xC20 && low <= 0xC4C)
    return (u8)((low - 0xC20) / 4);
  if (low >= 0xE20 && low <= 0xE4C)
    return (u8)((low - 0xE20) / 4);
  return 0;
}

static u32 ph_draw_regaddr(hegel_testcase *tc)
{
  switch (hegel_draw_int(tc, 0, 3)) {
  case 0:
    return ph_named[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(ph_named) - 1)].reg;
  case 1:
    return (u32)hegel_draw_int(tc, 0xC1C, 0xC50);
  case 2:
    return (u32)hegel_draw_int(tc, 0xE1C, 0xE50) | ((u32)hegel_draw_int(tc, 0, 15) << 12);
  default:
    return (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  }
}

static u32 ph_snap[sizeof(((struct rtl_phy *)0)->tx_power_by_rate_offset) / sizeof(u32)];

static void test_store_contract(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_phy *rtlphy = &rtl_priv(hw)->phy;
  u32 band = (u32)hegel_draw_int(tc, 0, 3);
  u32 rfpath = (u32)hegel_draw_int(tc, 0, 5);
  u32 txnum = (u32)hegel_draw_int(tc, 0, 5);
  u32 regaddr = ph_draw_regaddr(tc);
  u32 mask = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 data = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u8 sec = _rtl92ee_get_rate_section_index(regaddr);
  u8 msec = ph_model_section(regaddr);
  bool valid = band <= BAND_ON_5G && rfpath <= RF90_PATH_D && txnum <= 3;
  size_t nwords = ARRAY_SIZE(ph_snap), i;
  char note[128];

  snprintf(note, sizeof note, "band %u path %u txnum %u reg 0x%08x -> section %u",
           band, rfpath, txnum, regaddr, sec);
  hegel_note(tc, note);
  HEGEL_ASSERT(sec < TX_PWR_BY_RATE_NUM_SECTION, "section %u out of range", sec);
  HEGEL_ASSERT(sec == msec, "section %u for reg 0x%08x, model %u", sec, regaddr, msec);

  for (i = 0; i < nwords; i++)
    ((u32 *)rtlphy->tx_power_by_rate_offset)[i] = (u32)(i * 0x9E3779B1u);
  memcpy(ph_snap, rtlphy->tx_power_by_rate_offset, sizeof ph_snap);
  if (valid)
    ph_snap[((band * TX_PWR_BY_RATE_NUM_RF + rfpath) * TX_PWR_BY_RATE_NUM_RF + txnum)
            * TX_PWR_BY_RATE_NUM_RATE + sec] = data;

  _rtl92ee_store_tx_power_by_rate(hw, (enum band_type)band, (enum radio_path)rfpath, txnum,
                                  regaddr, mask, data);
  HEGEL_ASSERT(memcmp(ph_snap, rtlphy->tx_power_by_rate_offset, sizeof ph_snap) == 0,
               "store changed the wrong slots (valid=%d)", valid);
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_base_roundtrip, 1000);
  rc |= hegel_run_test_result_n(test_convert_model, 1000);
  rc |= hegel_run_test_result_n(test_init_zeroes, 500);
  rc |= hegel_run_test_result_n(test_store_contract, 1000);
  return rc;
}
