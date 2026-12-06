/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_update_hal_rate_tbl() -> rtl92ee_update_hal_rate_mask() and
** _rtl92ee_mrate_idx_to_arfr_id(): the 7-byte H2C RA_MASK command the
** driver sends when a station's rates change.
**
** Generated: interface mode (station / mesh / AP / ad-hoc), the link's
** 40 MHz flag, RF type (1T1R / 2T2R), the station's aid, HT capability bits,
** legacy rate bitmap and MCS rx masks, its wireless mode (B / G / N 2.4 /
** N 5 / AC / unknown), the rssi level, update_bw.
**
** Contract checks (stated independently of the code's tables):
**   - exactly one H2C, id H2C_92E_RA_MASK, length 7;
**   - byte 0 is the mac id: 0 for station / mesh, aid + 1 for AP / ad-hoc;
**   - byte 1 low 7 bits = the station's ratr_index, which is one of the
**     firmware's rate ids {0, 2, 6, 8}: B -> 8 (B only), G -> 6 (BG),
**     N 2.4 -> 0 (BGN 40 MHz) or 2 (BGN 20 MHz) by bandwidth, others -> 0;
**     bit 7 (short GI) only for N 2.4 with SGI capability for the chosen
**     width and mac id 0;
**   - byte 2 = bandwidth | (!update_bw) << 3;
**   - bytes 3..6 = the rate bitmap, which is a subset of what the station
**     advertises (legacy | MCS0-7 << 12 | MCS8-15 << 20; ad-hoc: all 12
**     legacy rates), of CCK for B mode, of legacy rates for G mode, and
**     never has a 2-stream MCS (bits 20+) on a 1T1R chip;
**   - with rssi level 1, N 2.4 keeps no legacy rate. */
#include "extra_hw.h"

static const enum nl80211_iftype opmodes[] = { NL80211_IFTYPE_STATION,
                                               NL80211_IFTYPE_MESH_POINT,
                                               NL80211_IFTYPE_AP, NL80211_IFTYPE_ADHOC };
static const u16 wmodes[] = { WIRELESS_MODE_B, WIRELESS_MODE_G, WIRELESS_MODE_N_24G,
                              WIRELESS_MODE_N_5G, WIRELESS_MODE_AC_5G, WIRELESS_MODE_UNKNOWN };

static void test_rate_mask(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = hw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_mac *mac = rtl_mac(rtlpriv);
  struct ieee80211_sta *sta = hegel_alloc(tc, sizeof(*sta) + sizeof(struct rtl_sta_info));
  struct rtl_sta_info *se = (struct rtl_sta_info *)sta->drv_priv;
  enum nl80211_iftype op = opmodes[hegel_draw_int(tc, 0, 3)];
  u16 wm = wmodes[hegel_draw_int(tc, 0, 5)];
  u8 rf = HEGEL_DRAW_BOOL() ? RF_2T2R : RF_1T1R;
  u8 rssi = (u8)hegel_draw_int(tc, 0, 3);
  bool update_bw = HEGEL_DRAW_BOOL();
  u32 adv, bm;
  u8 bw, macid, id, want_id, *b;
  bool sgi_cap;

  mac->opmode = op;
  mac->bw_40 = (u8)hegel_draw_int(tc, 0, 1);
  rtlpriv->phy.rf_type = rf;
  rtlpriv->dm.useramask = true;
  sta->aid = (u16)hegel_draw_int(tc, 1, 2007);
  sta->deflink.ht_cap.cap = (u16)hegel_draw_int(tc, 0, 0xffff);
  sta->deflink.supp_rates[0] = (u32)hegel_draw_int(tc, 0, 0xfff);
  sta->deflink.ht_cap.mcs.rx_mask[0] = (u8)hegel_draw_int(tc, 0, 255);
  sta->deflink.ht_cap.mcs.rx_mask[1] = (u8)hegel_draw_int(tc, 0, 255);
  se->wireless_mode = wm;
  {
    char msg[128];
    snprintf(msg, sizeof msg, "op=%d mode=0x%x rf=%u rssi=%u aid=%u cap=0x%x supp=0x%x mcs=%02x%02x",
             op, wm, rf, rssi, sta->aid, sta->deflink.ht_cap.cap, sta->deflink.supp_rates[0],
             sta->deflink.ht_cap.mcs.rx_mask[1], sta->deflink.ht_cap.mcs.rx_mask[0]);
    hegel_note(tc, msg);
  }

  rtl92ee_update_hal_rate_tbl(hw, sta, rssi, update_bw);

  HEGEL_ASSERT(hw_h2c_n == 1, "%d H2C commands sent, expected 1", hw_h2c_n);
  HEGEL_ASSERT(hw_h2c_log[0].id == H2C_92E_RA_MASK && hw_h2c_log[0].len == 7,
               "H2C id 0x%x len %u", hw_h2c_log[0].id, hw_h2c_log[0].len);
  b = hw_h2c_log[0].buf;

  if (op == NL80211_IFTYPE_STATION || op == NL80211_IFTYPE_MESH_POINT) {
    bw = mac->bw_40;
    macid = 0;
  } else {
    bw = (sta->deflink.ht_cap.cap & IEEE80211_HT_CAP_SUP_WIDTH_20_40) ? 1 : 0;
    macid = (u8)(sta->aid + 1);
  }
  HEGEL_ASSERT(b[0] == macid, "mac id %u, expected %u (aid %u)", b[0], macid, sta->aid);

  if (wm == WIRELESS_MODE_B)
    want_id = 8;
  else if (wm == WIRELESS_MODE_G)
    want_id = 6;
  else if (wm == WIRELESS_MODE_N_24G)
    want_id = bw ? 0 : 2;
  else
    want_id = 0;
  id = b[1] & 0x7f;
  HEGEL_ASSERT(id == want_id, "rate id %u for mode 0x%x bw %u, expected %u", id, wm, bw, want_id);
  HEGEL_ASSERT(se->ratr_index == id, "sta ratr_index %u != sent rate id %u", se->ratr_index, id);

  sgi_cap = bw ? (sta->deflink.ht_cap.cap & IEEE80211_HT_CAP_SGI_40)
               : (sta->deflink.ht_cap.cap & IEEE80211_HT_CAP_SGI_20);
  HEGEL_ASSERT(!!(b[1] & 0x80) == (wm == WIRELESS_MODE_N_24G && sgi_cap && macid == 0),
               "short GI bit %d (mode 0x%x, sgi cap %d, mac id %u)", !!(b[1] & 0x80), wm,
               !!sgi_cap, macid);
  HEGEL_ASSERT(b[2] == (u8)(bw | ((!update_bw) << 3)), "byte 2 = 0x%x, bw %u update_bw %d",
               b[2], bw, update_bw);

  bm = (u32)b[3] | ((u32)b[4] << 8) | ((u32)b[5] << 16) | ((u32)b[6] << 24);
  adv = (op == NL80211_IFTYPE_ADHOC ? 0xfff : sta->deflink.supp_rates[0]) |
        ((u32)sta->deflink.ht_cap.mcs.rx_mask[0] << 12) |
        ((u32)sta->deflink.ht_cap.mcs.rx_mask[1] << 20);
  HEGEL_ASSERT((bm & ~adv) == 0, "rate bitmap 0x%x has rates the station lacks (0x%x)", bm, adv);
  if (wm == WIRELESS_MODE_B)
    HEGEL_ASSERT((bm & ~0xfu) == 0, "B mode bitmap 0x%x beyond CCK", bm);
  if (wm == WIRELESS_MODE_G)
    HEGEL_ASSERT((bm & ~0xfffu) == 0, "G mode bitmap 0x%x has HT rates", bm);
  if (rf == RF_1T1R)
    HEGEL_ASSERT((bm & 0xfff00000u) == 0, "1T1R bitmap 0x%x has 2-stream MCS", bm);
  if (wm == WIRELESS_MODE_N_24G && rssi == 1)
    HEGEL_ASSERT((bm & 0xfffu) == 0, "N rssi-level-1 bitmap 0x%x keeps legacy rates", bm);
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_rate_mask, 1000);
  return 0;
}
