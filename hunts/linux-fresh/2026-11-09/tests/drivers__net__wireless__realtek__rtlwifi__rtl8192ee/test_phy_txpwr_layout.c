/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: the tx-power-by-rate table has ONE layout, used by three
** pieces of code that must agree on it:
**   - _rtl92ee_set_txpower_index(): rate -> (TXAGC register, byte) it writes;
**   - _rtl92ee_get_rate_section_index(): TXAGC register -> section of
**     tx_power_by_rate_offset[band][path][txnum][section] (how the PG table
**     rows, keyed by register, are stored);
**   - _rtl92ee_get_txpower_by_rate(): rate -> (section, byte shift) it reads.
** Property: for every path A/B and every valid rate, the section and the
** byte the reader uses are the section of the register the writer writes
** and the byte of that register it writes.  (The PG table and
** phy_convert_txpwr_dbm_to_rel_val() follow the writer's layout: path A
** CCK 1M is byte 1 of 0xe08, path B 11M is byte 0 of 0x86c, ...) */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl8192ee/table.c"
#include "rtl_harness.h"
#include "extra_phy.h"

static const u32 ph_txagc_regs[] = {
  RTXAGC_A_RATE18_06, RTXAGC_A_RATE54_24, RTXAGC_A_CCK1_MCS32, RTXAGC_A_MCS03_MCS00,
  RTXAGC_A_MCS07_MCS04, RTXAGC_A_MCS11_MCS08, RTXAGC_A_MCS15_MCS12,
  RTXAGC_B_RATE18_06, RTXAGC_B_RATE54_24, RTXAGC_B_CCK1_55_MCS32, RTXAGC_B_MCS03_MCS00,
  RTXAGC_B_MCS07_MCS04, RTXAGC_B_MCS11_MCS08, RTXAGC_B_MCS15_MCS12,
  RTXAGC_B_CCK11_A_CCK2_11,
};
#define PH_NREGS ((int)ARRAY_SIZE(ph_txagc_regs))

static void test_txpwr_layout(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_phy *rtlphy = &rtl_priv(hw)->phy;
  enum radio_path path = (enum radio_path)hegel_draw_int(tc, RF90_PATH_A, RF90_PATH_B);
  u8 rate = ph_draw_rate(tc);
  u8 marker = 0x2A;
  int wreg = -1, wbyte = -1, nwritten = 0;
  int r, k, t, s;
  u8 b[4];
  u32 word, got, want;
  u8 sec_r, sec_w;
  char note[160];

  for (k = 0; k < 4; k++)
    b[k] = (u8)((hegel_draw_int(tc, 0, 63)) | (k << 6));      /* 4 distinct bytes */
  word = (u32)b[0] | ((u32)b[1] << 8) | ((u32)b[2] << 16) | ((u32)b[3] << 24);

  snprintf(note, sizeof note, "path=%d rate=0x%02x word=0x%08x", path, rate, word);
  hegel_note(tc, note);

  /* Which register and byte does the writer use? (all baseband zero first) */
  _rtl92ee_set_txpower_index(hw, marker, path, rate);
  for (r = 0; r < PH_NREGS; r++) {
    u32 v = ph_bb(ph_txagc_regs[r]);

    for (k = 0; k < 4; k++) {
      if (((v >> (8 * k)) & 0xFF) == 0)
        continue;
      HEGEL_ASSERT(((v >> (8 * k)) & 0xFF) == marker,
                   "writer put 0x%02x, not the index 0x%02x", (v >> (8 * k)) & 0xFF, marker);
      wreg = r;
      wbyte = k;
      nwritten++;
    }
  }
  HEGEL_ASSERT(nwritten == 1, "writer touched %d TXAGC bytes for path %d rate 0x%02x",
               nwritten, path, rate);
  if (wreg < 0)
    return;

  /* The section the store side files that register under. */
  sec_w = _rtl92ee_get_rate_section_index(ph_txagc_regs[wreg]);
  sec_r = _rtl92ee_phy_get_ratesection_intxpower_byrate(path, rate);
  snprintf(note, sizeof note, "writer: reg 0x%03x byte %d (section %u); reader section %u",
           ph_txagc_regs[wreg], wbyte, sec_w, sec_r);
  hegel_note(tc, note);
  HEGEL_ASSERT(sec_r == sec_w, "path %d rate 0x%02x: reader section %u, writer's register "
               "0x%03x is section %u", path, rate, sec_r, ph_txagc_regs[wreg], sec_w);

  /* Same word in every slot of this path: only the byte choice matters now. */
  for (t = 0; t < TX_PWR_BY_RATE_NUM_RF; t++)
    for (s = 0; s < TX_PWR_BY_RATE_NUM_SECTION; s++)
      rtlphy->tx_power_by_rate_offset[BAND_ON_2_4G][path][t][s] = word;

  got = _rtl92ee_get_txpower_by_rate(hw, BAND_ON_2_4G, path, rate);
  want = b[wbyte];
  HEGEL_ASSERT(got == want, "path %d rate 0x%02x: reader took 0x%02x, the writer's byte %d "
               "holds 0x%02x", path, rate, got, wbyte, want);
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_txpwr_layout, 500);
  return 0;
}
