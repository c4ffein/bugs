/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* _rtl8192ee_read_power_value_fromprom(): PROM tx-power area -> struct
** txpower_info_2g / _5g.  The caller passes uninitialised stack structs and
** then copies these fields, per RF path, into rtl_efuse:
**   2.4 GHz: index_cck_base[0..5], index_bw40_base[0..4],
**            cck_diff / ofdm_diff / bw20_diff / bw40_diff [0..3];
**   5 GHz:   index_bw40_base[0..13], ofdm / bw20 / bw40 / bw80 diff [0..3].
**
** P1 coverage: every consumed field is written, on the PROM path and on the
**    default-value path (caller's autoload_fail, or PROM byte 0x11 == 0xFF).
**    Checked by running twice over structs pre-filled with two different
**    patterns: a field equal to the pattern both times was never written.
** P2 defaults: on the default path, the per-path index-0 values the code
**    assigns in its i == 0 branch (2.4 GHz bw20 2, ofdm 4; 5 GHz ofdm 4,
**    bw20 0) are what the struct holds afterwards; bases are 0x2D / 0x2A.
** P3 PROM path: every consumed diff is a sign-extended 4-bit value
**    (0..7 or 0xF8..0xFF), and a 2.4 GHz base is the PROM byte, or 0x2D
**    when the byte is blank (0xFF). */
#include "extra_hw.h"

#define PA 0xA5
#define PB 0x5A

static void run_prom(struct ieee80211_hw *hw, u8 *hwinfo, bool fail, u8 fill,
                     struct txpower_info_2g *p2, struct txpower_info_5g *p5)
{
  memset(p2, fill, sizeof *p2);
  memset(p5, fill, sizeof *p5);
  _rtl8192ee_read_power_value_fromprom(hw, p2, p5, fail, hwinfo);
}

static int untouched(u8 a, u8 b) { return a == PA && b == PB; }
static int is_nibble_sx(u8 v) { return v <= 7 || v >= 0xF8; }

static void test_prom(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = hw_new();
  u8 *hwinfo = hegel_alloc(tc, HWSET_MAX_SIZE);
  struct txpower_info_2g a2, b2;
  struct txpower_info_5g a5, b5;
  bool fail = HEGEL_DRAW_BOOL();
  bool blank11 = HEGEL_DRAW_BOOL();
  int nff = hegel_draw_int(tc, 0, 12);
  int rf, k, i;
  bool deflt;

  hegel_draw_bytes(tc, 0xA8, 0xA8, hwinfo + EEPROM_TX_PWR_INX, 0xA8);
  for (i = 0; i < nff; i++)
    hwinfo[hegel_draw_int(tc, EEPROM_TX_PWR_INX, EEPROM_TX_PWR_INX + 0xA7)] = 0xFF;
  if (blank11)
    hwinfo[EEPROM_TX_PWR_INX + 1] = 0xFF;
  deflt = fail || hwinfo[EEPROM_TX_PWR_INX + 1] == 0xFF;
  {
    char msg[64];
    snprintf(msg, sizeof msg, "autoload_fail=%d byte0x11=0x%02x", fail,
             hwinfo[EEPROM_TX_PWR_INX + 1]);
    hegel_note(tc, msg);
  }

  run_prom(hw, hwinfo, fail, PA, &a2, &a5);
  run_prom(hw, hwinfo, fail, PB, &b2, &b5);

  for (rf = 0; rf < MAX_RF_PATH; rf++) {
    for (k = 0; k < MAX_CHNL_GROUP_24G; k++)
      HEGEL_ASSERT(!untouched(a2.index_cck_base[rf][k], b2.index_cck_base[rf][k]),
                   "default=%d: 2G index_cck_base[%d][%d] never written", deflt, rf, k);
    for (k = 0; k < MAX_CHNL_GROUP_24G - 1; k++)
      HEGEL_ASSERT(!untouched(a2.index_bw40_base[rf][k], b2.index_bw40_base[rf][k]),
                   "default=%d: 2G index_bw40_base[%d][%d] never written", deflt, rf, k);
    for (k = 0; k < MAX_CHNL_GROUP_5G; k++)
      HEGEL_ASSERT(!untouched(a5.index_bw40_base[rf][k], b5.index_bw40_base[rf][k]),
                   "default=%d: 5G index_bw40_base[%d][%d] never written", deflt, rf, k);
    for (i = 0; i < MAX_TX_COUNT; i++) {
      HEGEL_ASSERT(!untouched(a2.cck_diff[rf][i], b2.cck_diff[rf][i]) &&
                   !untouched(a2.ofdm_diff[rf][i], b2.ofdm_diff[rf][i]) &&
                   !untouched(a2.bw20_diff[rf][i], b2.bw20_diff[rf][i]) &&
                   !untouched(a2.bw40_diff[rf][i], b2.bw40_diff[rf][i]),
                   "default=%d: a 2G diff [%d][%d] never written (cck %d ofdm %d bw20 %d bw40 %d)",
                   deflt, rf, i, untouched(a2.cck_diff[rf][i], b2.cck_diff[rf][i]),
                   untouched(a2.ofdm_diff[rf][i], b2.ofdm_diff[rf][i]),
                   untouched(a2.bw20_diff[rf][i], b2.bw20_diff[rf][i]),
                   untouched(a2.bw40_diff[rf][i], b2.bw40_diff[rf][i]));
      HEGEL_ASSERT(!untouched(a5.ofdm_diff[rf][i], b5.ofdm_diff[rf][i]) &&
                   !untouched(a5.bw20_diff[rf][i], b5.bw20_diff[rf][i]) &&
                   !untouched(a5.bw40_diff[rf][i], b5.bw40_diff[rf][i]) &&
                   !untouched(a5.bw80_diff[rf][i], b5.bw80_diff[rf][i]),
                   "default=%d: a 5G diff [%d][%d] never written (ofdm %d bw20 %d bw40 %d bw80 %d)",
                   deflt, rf, i, untouched(a5.ofdm_diff[rf][i], b5.ofdm_diff[rf][i]),
                   untouched(a5.bw20_diff[rf][i], b5.bw20_diff[rf][i]),
                   untouched(a5.bw40_diff[rf][i], b5.bw40_diff[rf][i]),
                   untouched(a5.bw80_diff[rf][i], b5.bw80_diff[rf][i]));
    }

    if (deflt) {
      for (k = 0; k < MAX_CHNL_GROUP_24G; k++)
        HEGEL_ASSERT(a2.index_cck_base[rf][k] == 0x2D && a2.index_bw40_base[rf][k] == 0x2D,
                     "default 2G base [%d][%d] = 0x%x / 0x%x, expected 0x2D", rf, k,
                     a2.index_cck_base[rf][k], a2.index_bw40_base[rf][k]);
      for (k = 0; k < MAX_CHNL_GROUP_5G; k++)
        HEGEL_ASSERT(a5.index_bw40_base[rf][k] == 0x2A, "default 5G base [%d][%d] = 0x%x",
                     rf, k, a5.index_bw40_base[rf][k]);
      HEGEL_ASSERT(a2.bw20_diff[rf][0] == 0x02 && a2.ofdm_diff[rf][0] == 0x04,
                   "default 2G diffs [%d][0]: bw20 0x%x ofdm 0x%x, expected 2 / 4", rf,
                   a2.bw20_diff[rf][0], a2.ofdm_diff[rf][0]);
      HEGEL_ASSERT(a5.ofdm_diff[rf][0] == 0x04 && a5.bw20_diff[rf][0] == 0x00,
                   "default 5G diffs [%d][0]: ofdm 0x%x bw20 0x%x, expected 4 / 0", rf,
                   a5.ofdm_diff[rf][0], a5.bw20_diff[rf][0]);
    } else {
      int base = EEPROM_TX_PWR_INX + 42 * rf;

      for (k = 0; k < MAX_CHNL_GROUP_24G; k++) {
        u8 raw = hwinfo[base + k];
        u8 want = raw == 0xFF ? 0x2D : raw;
        HEGEL_ASSERT(a2.index_cck_base[rf][k] == want, "PROM 2G cck base [%d][%d] = 0x%x, "
                     "PROM byte 0x%x, expected 0x%x", rf, k, a2.index_cck_base[rf][k], raw, want);
      }
      for (k = 0; k < MAX_CHNL_GROUP_24G - 1; k++) {
        u8 raw = hwinfo[base + 6 + k];
        u8 want = raw == 0xFF ? 0x2D : raw;
        HEGEL_ASSERT(a2.index_bw40_base[rf][k] == want, "PROM 2G bw40 base [%d][%d] = 0x%x, "
                     "PROM byte 0x%x, expected 0x%x", rf, k, a2.index_bw40_base[rf][k], raw, want);
      }
      for (i = 0; i < MAX_TX_COUNT; i++) {
        HEGEL_ASSERT(is_nibble_sx(a2.cck_diff[rf][i]) && is_nibble_sx(a2.ofdm_diff[rf][i]) &&
                     is_nibble_sx(a2.bw20_diff[rf][i]) && is_nibble_sx(a2.bw40_diff[rf][i]),
                     "PROM 2G diff [%d][%d] not a signed nibble: %x %x %x %x", rf, i,
                     a2.cck_diff[rf][i], a2.ofdm_diff[rf][i], a2.bw20_diff[rf][i],
                     a2.bw40_diff[rf][i]);
        HEGEL_ASSERT(is_nibble_sx(a5.ofdm_diff[rf][i]) && is_nibble_sx(a5.bw20_diff[rf][i]) &&
                     is_nibble_sx(a5.bw40_diff[rf][i]) && is_nibble_sx(a5.bw80_diff[rf][i]),
                     "PROM 5G diff [%d][%d] not a signed nibble: %x %x %x %x", rf, i,
                     a5.ofdm_diff[rf][i], a5.bw20_diff[rf][i], a5.bw40_diff[rf][i],
                     a5.bw80_diff[rf][i]);
      }
    }
  }
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_prom, 1000);
  return 0;
}
