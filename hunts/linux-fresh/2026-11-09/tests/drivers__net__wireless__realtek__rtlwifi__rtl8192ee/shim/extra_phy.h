/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* extra_phy.h — what the rtl8192ee phy.c tests (test_phy_*.c) share.
**
** Include AFTER rtl8192ee/phy.c, rtl8192ee/rf.c and rtl_harness.h.  It
** defines the few rtlwifi functions phy.c calls that live in files not
** compiled into the test (dm.c: DIG / CCA writes; ps.c: NIC enable /
** disable), with simple faithful behaviour (record the value), and small
** helpers over the harness register files. */
#ifndef EXTRA_PHY_H
#define EXTRA_PHY_H

/* ---- rtlwifi functions outside the TU ---- */

/* dm.c writes the IGI into 0xc50 / 0xc58 and remembers it; the phy code
** only needs it remembered. */
void rtl92ee_dm_write_dig(struct ieee80211_hw *hw, u8 current_igi)
{
  struct rtl_priv *rtlpriv = rtl_priv(hw);

  rtlpriv->dm_digtable.cur_igvalue = current_igi;
}

void rtl92ee_dm_write_cck_cca_thres(struct ieee80211_hw *hw, u8 cur_thres)
{
  struct rtl_priv *rtlpriv = rtl_priv(hw);

  rtlpriv->dm_digtable.cur_cck_cca_thres = cur_thres;
}

bool rtl_ps_enable_nic(struct ieee80211_hw *hw)
{
  (void)hw;
  return true;
}

bool rtl_ps_disable_nic(struct ieee80211_hw *hw)
{
  (void)hw;
  return true;
}

/* ---- register-file helpers ---- */

/* Baseband word at byte address addr, as the harness's get/set_bbreg ops see it. */
static u32 ph_bb(u32 addr)
{
  return rh_bb[(addr % RH_BB_SIZE) / 4];
}

static void ph_bb_put(u32 addr, u32 v)
{
  rh_bb[(addr % RH_BB_SIZE) / 4] = v;
}

/* MAC dword (where rtl92ee_phy_query/set_bb_reg keep the baseband, through
** rtlpriv->io). */
static u32 ph_mac32(u32 addr)
{
  u32 v;

  memcpy(&v, &rh_mac[addr % RH_MAC_SIZE], 4);
  return v;
}

static void ph_mac32_put(u32 addr, u32 v)
{
  memcpy(&rh_mac[addr % RH_MAC_SIZE], &v, 4);
}

/* Sign-extend a 10-bit IQK value to 32 bits, as the driver does. */
static u32 ph_sx10(u32 v)
{
  return (v & 0x200) ? (v | 0xFFFFFC00u) : v;
}

static u32 ph_shift(u32 mask)
{
  return mask ? (u32)__builtin_ctz(mask) : 0;
}

/* A contiguous non-empty bit mask inside the low `width` bits (width <= 32). */
static u32 ph_draw_mask(hegel_testcase *tc, int width)
{
  int lo = hegel_draw_int(tc, 0, width - 1);
  int n = hegel_draw_int(tc, 1, width - lo);
  u32 m = (n >= 32) ? 0xFFFFFFFFu : ((1u << n) - 1u);

  return m << lo;
}

/* A drawn value that fits a mask's field (data <= mask >> shift). */
static u32 ph_draw_field(hegel_testcase *tc, u32 mask)
{
  u32 fmax = mask >> ph_shift(mask);

  return (u32)hegel_draw_u64(tc, 0, fmax);
}

/* A valid rtl8192ee 2.4 GHz rate (DESC92C_RATE1M .. DESC92C_RATEMCS15). */
static u8 ph_draw_rate(hegel_testcase *tc)
{
  return (u8)hegel_draw_int(tc, DESC92C_RATE1M, DESC92C_RATEMCS15);
}

#endif /* EXTRA_PHY_H */
