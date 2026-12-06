/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: channel switching, two properties.
**
**   cmdarray        _rtl92ee_phy_set_sw_chnl_cmdarray(table, idx, size, ...)
**                   fills entry idx and returns true when idx < size;
**                   otherwise returns false; it never touches another
**                   entry.
**   sw_chnl         rtl92ee_phy_sw_chnl() on a running adapter, channel
**                   1..14, 1 or 2 RF paths: returns 1, leaves no switch in
**                   progress, sets the low byte of each path's cached
**                   RF 0x18 value (rfreg_chnlval) to the channel and writes
**                   its low 10 bits into RF 0x18 of that path only; when
**                   tx power comes from the efuse it programs the TXAGC
**                   registers, every byte of which stays <= MAX_POWER_INDEX. */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl8192ee/table.c"
#include "rtl_harness.h"
#include "extra_phy.h"

/* ---- cmdarray ---- */

#define PH_CMDS 8

static void test_cmdarray(hegel_testcase *tc)
{
  struct swchnlcmd tab[PH_CMDS], before[PH_CMDS];
  u32 size = (u32)hegel_draw_int(tc, 0, PH_CMDS);
  u32 idx = (u32)hegel_draw_int(tc, 0, PH_CMDS + 2);
  enum swchnlcmd_id id = (enum swchnlcmd_id)hegel_draw_int(tc, CMDID_END, CMDID_RF_WRITEREG);
  u32 p1 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 p2 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  u32 d = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  bool ret;
  int i;

  for (i = 0; i < PH_CMDS; i++) {
    tab[i].cmdid = CMDID_BBREGWRITE10;
    tab[i].para1 = 0x1000u + i;
    tab[i].para2 = 0x2000u + i;
    tab[i].msdelay = 0x3000u + i;
  }
  memcpy(before, tab, sizeof tab);
  if (idx < size) {
    before[idx].cmdid = id;
    before[idx].para1 = p1;
    before[idx].para2 = p2;
    before[idx].msdelay = d;
  }
  ret = _rtl92ee_phy_set_sw_chnl_cmdarray(tab, idx, size, id, p1, p2, d);
  HEGEL_ASSERT(ret == (idx < size), "idx %u size %u returned %d", idx, size, ret);
  HEGEL_ASSERT(memcmp(tab, before, sizeof tab) == 0, "idx %u size %u: wrong entries changed",
               idx, size);
}

/* ---- sw_chnl ---- */

static const u32 ph_txagc_regs[] = {
  RTXAGC_A_RATE18_06, RTXAGC_A_RATE54_24, RTXAGC_A_CCK1_MCS32, RTXAGC_A_MCS03_MCS00,
  RTXAGC_A_MCS07_MCS04, RTXAGC_A_MCS11_MCS08, RTXAGC_A_MCS15_MCS12,
  RTXAGC_B_RATE18_06, RTXAGC_B_RATE54_24, RTXAGC_B_CCK1_55_MCS32, RTXAGC_B_MCS03_MCS00,
  RTXAGC_B_MCS07_MCS04, RTXAGC_B_MCS11_MCS08, RTXAGC_B_MCS15_MCS12,
  RTXAGC_B_CCK11_A_CCK2_11,
};

static void test_sw_chnl(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_phy *rtlphy = &rtlpriv->phy;
  struct rtl_efuse *efuse = rtl_efuse(rtlpriv);
  u8 ch = (u8)hegel_draw_int(tc, 1, 14);
  u8 npath = (u8)hegel_draw_int(tc, 1, 2);
  bool from_efuse = hegel_draw_bool(tc);
  u32 cache[2], rf[2], want;
  u8 ret;
  int p, r, k;
  char note[128];

  set_hal_start(rtl_hal(rtlpriv));
  rtl_hal(rtlpriv)->current_bandtype = BAND_ON_2_4G;
  rtlphy->current_channel = ch;
  rtlphy->num_total_rfpath = npath;
  rtlphy->current_chan_bw = (u8)hegel_draw_int(tc, HT_CHANNEL_WIDTH_20, HT_CHANNEL_WIDTH_20_40);
  for (p = 0; p < 2; p++) {
    cache[p] = (u32)hegel_draw_int(tc, 0, 0xFFFFF);
    rf[p] = (u32)hegel_draw_int(tc, 0, 0xFFFFF);
    rtlphy->rfreg_chnlval[p] = cache[p];
    rh_rf[p][RF_CHNLBW] = rf[p];
  }
  efuse->txpwr_fromeprom = from_efuse;
  efuse->eeprom_regulatory = (u8)hegel_draw_int(tc, 0, 2);
  for (p = 0; p < 2; p++) {
    efuse->txpwrlevel_cck[p][ch - 1] = (u8)hegel_draw_int(tc, 0, 63);
    efuse->txpwrlevel_ht40_1s[p][ch - 1] = (u8)hegel_draw_int(tc, 0, 63);
    efuse->txpwr_legacyhtdiff[p][TX_1S] = (s8)hegel_draw_int(tc, -8, 7);
    for (k = TX_1S; k <= TX_2S; k++) {
      efuse->txpwr_ht20diff[p][k] = (s8)hegel_draw_int(tc, -8, 7);
      efuse->txpwr_ht40diff[p][k] = (s8)hegel_draw_int(tc, -8, 7);
    }
  }
  snprintf(note, sizeof note, "ch %u paths %u efuse power %d bw %u", ch, npath, from_efuse,
           rtlphy->current_chan_bw);
  hegel_note(tc, note);

  ret = rtl92ee_phy_sw_chnl(hw);
  HEGEL_ASSERT(ret == 1, "sw_chnl returned %u", ret);
  HEGEL_ASSERT(!rtlphy->sw_chnl_inprogress, "switch still marked in progress");
  for (p = 0; p < 2; p++) {
    if (p < npath) {
      want = (cache[p] & 0xfffff00) | ch;
      HEGEL_ASSERT(rtlphy->rfreg_chnlval[p] == want, "path %d cache 0x%05x, expected 0x%05x",
                   p, rtlphy->rfreg_chnlval[p], want);
      want = (rf[p] & ~0x3FFu) | (want & 0x3FF);
    } else {
      want = rf[p];
    }
    HEGEL_ASSERT(rh_rf[p][RF_CHNLBW] == want, "path %d RF 0x18 = 0x%05x, expected 0x%05x", p,
                 rh_rf[p][RF_CHNLBW], want);
  }
  for (r = 0; r < (int)ARRAY_SIZE(ph_txagc_regs); r++) {
    u32 v = ph_bb(ph_txagc_regs[r]);

    if (!from_efuse)
      HEGEL_ASSERT(v == 0, "TXAGC 0x%03x written (0x%08x) without efuse power",
                   ph_txagc_regs[r], v);
    for (k = 0; k < 4; k++)
      HEGEL_ASSERT(((v >> (8 * k)) & 0xFF) <= MAX_POWER_INDEX,
                   "TXAGC 0x%03x byte %d = 0x%02x > MAX_POWER_INDEX", ph_txagc_regs[r], k,
                   (v >> (8 * k)) & 0xFF);
  }
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_cmdarray, 1000);
  rc |= hegel_run_test_result_n(test_sw_chnl, 500);
  return rc;
}
