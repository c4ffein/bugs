/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* _rtl92ee_read_txpower_info_from_hwpg() on the PROM path: the per-channel
** tx-power tables rtl_efuse ends up with, differential against a model of
** the PROM layout written from the parser's own structure (per RF path, 42
** bytes from 0x10 + 42 * rf):
**   +0..5   2.4 GHz CCK base, groups 0..5 (0xFF -> 0x2D)
**   +6..10  2.4 GHz HT40 base, groups 0..4 (0xFF -> 0x2D)
**   +11     bw20 diff (hi) / ofdm diff (lo) for 1 TX (0xFF -> 2 / 4)
**   +12..17 per extra TX: bw40 (hi) / bw20 (lo), then ofdm (hi) / cck (lo)
**   +18..31 5 GHz HT40 base, groups 0..13 (0xFF -> 0xFE)
**   +32     5 GHz bw20 (hi) / ofdm (lo) for 1 TX (0xFF -> 0 / 4)
**   +33..35 per extra TX: bw40 (hi) / bw20 (lo)
**   +36,37  5 GHz ofdm diff for TX 2 (hi), 3 (lo), 4 (lo of +37)
**   +38..41 bw80 (hi) / bw160 (lo) per TX
** every diff a sign-extended nibble, 0xFF bytes -> 0xFE where not stated.
** Channel -> group: 2.4 GHz 1-2/3-5/6-8/9-11/12-14 (CCK of 14: group 5);
** 5 GHz: the plan's 7 blocks of 7 channels, first four of a block in group
** 2b, last three in 2b + 1; 80 MHz block b = mean of groups 2b, 2b + 1.
** Also: thermal meter (0xBA, blank -> 0x1A) and regulatory (0xC1 & 7,
** blank -> 0). */
#include "extra_hw.h"

static u8 sx(u8 n) { return (n & 8) ? (u8)(n | 0xF0) : n; }
static u8 hi(u8 b) { return b >> 4; }
static u8 lo(u8 b) { return b & 0x0f; }
static int grp24(int ch) { return ch <= 2 ? 0 : (ch - 3) / 3 + 1; }

struct model {
  u8 cck[MAX_TX_COUNT], ofdm[MAX_TX_COUNT], bw20[MAX_TX_COUNT], bw40[MAX_TX_COUNT];
  u8 o5[MAX_TX_COUNT], b20_5[MAX_TX_COUNT], b40_5[MAX_TX_COUNT], b80_5[MAX_TX_COUNT];
  u8 cckb[6], b40b[5], b5[14];
};

static void model_rf(const u8 *p, struct model *m)
{
  int g, i;
  u8 b;

  for (g = 0; g < 6; g++)
    m->cckb[g] = p[g] == 0xFF ? 0x2D : p[g];
  for (g = 0; g < 5; g++)
    m->b40b[g] = p[6 + g] == 0xFF ? 0x2D : p[6 + g];
  b = p[11];
  m->bw40[0] = 0;
  m->cck[0] = 0;
  m->bw20[0] = b == 0xFF ? 0x02 : sx(hi(b));
  m->ofdm[0] = b == 0xFF ? 0x04 : sx(lo(b));
  for (i = 1; i < MAX_TX_COUNT; i++) {
    b = p[12 + 2 * (i - 1)];
    m->bw40[i] = b == 0xFF ? 0xFE : sx(hi(b));
    m->bw20[i] = b == 0xFF ? 0xFE : sx(lo(b));
    b = p[13 + 2 * (i - 1)];
    m->ofdm[i] = b == 0xFF ? 0xFE : sx(hi(b));
    m->cck[i] = b == 0xFF ? 0xFE : sx(lo(b));
  }
  for (g = 0; g < 14; g++)
    m->b5[g] = p[18 + g] == 0xFF ? 0xFE : p[18 + g];
  b = p[32];
  m->b40_5[0] = 0;
  m->b20_5[0] = b == 0xFF ? 0 : sx(hi(b));
  m->o5[0] = b == 0xFF ? 0x04 : sx(lo(b));
  for (i = 1; i < MAX_TX_COUNT; i++) {
    b = p[33 + (i - 1)];
    m->b40_5[i] = b == 0xFF ? 0xFE : sx(hi(b));
    m->b20_5[i] = b == 0xFF ? 0xFE : sx(lo(b));
  }
  m->o5[1] = p[36] == 0xFF ? 0xFE : sx(hi(p[36]));
  m->o5[2] = p[36] == 0xFF ? 0xFE : sx(lo(p[36]));
  m->o5[3] = p[37] == 0xFF ? 0xFE : sx(lo(p[37]));
  for (i = 0; i < MAX_TX_COUNT; i++)
    m->b80_5[i] = p[38 + i] == 0xFF ? 0xFE : sx(hi(p[38 + i]));
}

static void test_hwpg(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = hw_new();
  struct rtl_efuse *efu = rtl_efuse(rtl_priv(hw));
  u8 *hwinfo = hegel_alloc(tc, HWSET_MAX_SIZE);
  int nff = hegel_draw_int(tc, 0, 16);
  int rf, i, ch;
  struct model m;
  u8 th, reg;

  hegel_draw_bytes(tc, 0xA8, 0xA8, hwinfo + EEPROM_TX_PWR_INX, 0xA8);
  for (i = 0; i < nff; i++)
    hwinfo[hegel_draw_int(tc, EEPROM_TX_PWR_INX, EEPROM_TX_PWR_INX + 0xA7)] = 0xFF;
  if (hwinfo[EEPROM_TX_PWR_INX + 1] == 0xFF)   /* that byte selects the default path */
    hwinfo[EEPROM_TX_PWR_INX + 1] = 0x2D;
  hwinfo[EEPROM_THERMAL_METER_92E] = HEGEL_DRAW_BOOL() ? 0xFF : (u8)hegel_draw_int(tc, 0, 254);
  hwinfo[EEPROM_RF_BOARD_OPTION_92E] = (u8)hegel_draw_int(tc, 0, 255);

  _rtl92ee_read_txpower_info_from_hwpg(hw, false, hwinfo);

  for (rf = 0; rf < MAX_RF_PATH; rf++) {
    model_rf(hwinfo + EEPROM_TX_PWR_INX + 42 * rf, &m);
    for (ch = 1; ch <= 14; ch++) {
      u8 wc = ch == 14 ? m.cckb[5] : m.cckb[grp24(ch)];
      u8 wh = m.b40b[grp24(ch)];

      HEGEL_ASSERT(efu->txpwrlevel_cck[rf][ch - 1] == wc,
                   "rf %d ch %d: CCK level 0x%x, expected 0x%x", rf, ch,
                   efu->txpwrlevel_cck[rf][ch - 1], wc);
      HEGEL_ASSERT(efu->txpwrlevel_ht40_1s[rf][ch - 1] == wh,
                   "rf %d ch %d: HT40 level 0x%x, expected 0x%x", rf, ch,
                   efu->txpwrlevel_ht40_1s[rf][ch - 1], wh);
    }
    for (i = 0; i < CHANNEL_MAX_NUMBER_5G; i++) {
      u8 w = m.b5[2 * (i / 7) + (i % 7 >= 4)];
      HEGEL_ASSERT(efu->txpwr_5g_bw40base[rf][i] == w,
                   "rf %d 5G channel %u: base 0x%x, expected 0x%x", rf, channel5g[i],
                   efu->txpwr_5g_bw40base[rf][i], w);
    }
    for (i = 0; i < CHANNEL_MAX_NUMBER_5G_80M; i++) {
      u8 w = (u8)((m.b5[2 * i] + m.b5[2 * i + 1]) / 2);
      HEGEL_ASSERT(efu->txpwr_5g_bw80base[rf][i] == w,
                   "rf %d 80 MHz block %d: base 0x%x, expected 0x%x", rf, i,
                   efu->txpwr_5g_bw80base[rf][i], w);
    }
    for (i = 0; i < MAX_TX_COUNT; i++) {
      HEGEL_ASSERT((u8)efu->txpwr_cckdiff[rf][i] == m.cck[i] &&
                   (u8)efu->txpwr_legacyhtdiff[rf][i] == m.ofdm[i] &&
                   (u8)efu->txpwr_ht20diff[rf][i] == m.bw20[i] &&
                   (u8)efu->txpwr_ht40diff[rf][i] == m.bw40[i],
                   "rf %d tx %d: 2G diffs cck/ofdm/bw20/bw40 %x/%x/%x/%x, expected %x/%x/%x/%x",
                   rf, i, (u8)efu->txpwr_cckdiff[rf][i], (u8)efu->txpwr_legacyhtdiff[rf][i],
                   (u8)efu->txpwr_ht20diff[rf][i], (u8)efu->txpwr_ht40diff[rf][i],
                   m.cck[i], m.ofdm[i], m.bw20[i], m.bw40[i]);
      HEGEL_ASSERT((u8)efu->txpwr_5g_ofdmdiff[rf][i] == m.o5[i] &&
                   (u8)efu->txpwr_5g_bw20diff[rf][i] == m.b20_5[i] &&
                   (u8)efu->txpwr_5g_bw40diff[rf][i] == m.b40_5[i] &&
                   (u8)efu->txpwr_5g_bw80diff[rf][i] == m.b80_5[i],
                   "rf %d tx %d: 5G diffs ofdm/bw20/bw40/bw80 %x/%x/%x/%x, expected %x/%x/%x/%x",
                   rf, i, (u8)efu->txpwr_5g_ofdmdiff[rf][i], (u8)efu->txpwr_5g_bw20diff[rf][i],
                   (u8)efu->txpwr_5g_bw40diff[rf][i], (u8)efu->txpwr_5g_bw80diff[rf][i],
                   m.o5[i], m.b20_5[i], m.b40_5[i], m.b80_5[i]);
    }
  }

  th = hwinfo[EEPROM_THERMAL_METER_92E];
  HEGEL_ASSERT(efu->eeprom_thermalmeter == (th == 0xFF ? EEPROM_DEFAULT_THERMALMETER : th),
               "thermal meter 0x%x from PROM 0x%x", efu->eeprom_thermalmeter, th);
  HEGEL_ASSERT(efu->thermalmeter[0] == efu->eeprom_thermalmeter, "thermalmeter[0] 0x%x != 0x%x",
               efu->thermalmeter[0], efu->eeprom_thermalmeter);
  reg = hwinfo[EEPROM_RF_BOARD_OPTION_92E];
  HEGEL_ASSERT(efu->eeprom_regulatory == (reg == 0xFF ? 0 : (reg & 7)),
               "regulatory 0x%x from PROM 0x%x", efu->eeprom_regulatory, reg);
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_hwpg, 1000);
  return 0;
}
