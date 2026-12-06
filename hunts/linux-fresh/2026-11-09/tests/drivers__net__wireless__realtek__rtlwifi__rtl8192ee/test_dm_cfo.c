/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee carrier-frequency-offset tracking: the CFO the PHY reports per
** received packet (phy_status_rpt.path_cfotail[], an 8-bit two's-complement
** value: the sibling rtl8723be and rtw88 drivers declare it s8, rtl8821ae
** casts it to s8) feeds rtl92ee_dm_dynamic_atc_switch(), which trims the
** crystal capacitor toward zero offset.
**
** 1. test_cfo_tail_signed (trx.c): after rtl92ee_rx_query_desc() on a frame
**    of our BSS with a PHY status, dm.cfo_tail[path] is the signed CFO the
**    PHY reported.  (rtl8192ee's trx.h declares path_cfotail as u8 and
**    stores it with an (int) cast, so a negative offset arrives as +128..255.)
** 2. test_atc_direction (dm.c alone, signed CFO as input): the crystal cap
**    stays in [0, 0x3f], moves only in the direction of the average offset,
**    and the register REG_MAC_PHY_CTRL[23:12] holds cap | cap << 6 after a
**    change.
** 3. test_atc_end_to_end (trx.c then dm.c): a clearly negative CFO on both
**    paths never raises the crystal cap, a clearly positive one never lowers
**    it. */
#include "dm_tu.h"

#define FRAME_OFF (24 + 32)          /* descriptor + 4 * 8 bytes of PHY status */
#define RXBUF     (FRAME_OFF + 64)

/* A received data frame from our BSS with a PHY status carrying cfo[0..1]. */
static void feed_frame(struct ieee80211_hw *hw, u8 *buf, s8 cfo0, s8 cfo1)
{
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_stats st;
  struct ieee80211_rx_status rx;
  struct sk_buff skb;
  struct phy_status_rpt *phy = (struct phy_status_rpt *)(buf + 24);
  struct ieee80211_hdr *hdr = (struct ieee80211_hdr *)(buf + FRAME_OFF);
  __le32 *d = (__le32 *)buf;
  static const u8 bssid[ETH_ALEN] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55 };

  memset(&st, 0, sizeof st);
  memset(&rx, 0, sizeof rx);
  memset(&skb, 0, sizeof skb);
  memset(buf, 0, RXBUF);
  /* dword0: length 100, drv-info size 4 (x 8 bytes), shift 0, PHY status */
  d[0] = cpu_to_le32(100 | (4u << 16) | BIT(26));
  d[3] = cpu_to_le32(DESC_RATEMCS7);
  phy->path_cfotail[0] = (u8)cfo0;
  phy->path_cfotail[1] = (u8)cfo1;
  phy->cck_sig_qual_ofdm_pwdb_all = 0x80;
  hdr->frame_control = cpu_to_le16(IEEE80211_FTYPE_DATA);
  memcpy(hdr->addr1, rtlpriv->efuse.dev_addr, ETH_ALEN);
  memcpy(hdr->addr2, bssid, ETH_ALEN);
  memcpy(hdr->addr3, bssid, ETH_ALEN);
  memcpy(rtlpriv->mac80211.bssid, bssid, ETH_ALEN);
  skb.head = buf;
  skb.data = buf;
  skb.len = RXBUF;
  rtl92ee_rx_query_desc(hw, &st, &rx, buf, &skb);
}

static void test_cfo_tail_signed(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  u8 *buf = hegel_alloc(tc, RXBUF);
  s8 c0 = (s8)hegel_draw_int(tc, -128, 127);
  s8 c1 = (s8)hegel_draw_int(tc, -128, 127);
  u32 before = rtlpriv->dm.packet_count;

  feed_frame(hw, buf, c0, c1);
  HEGEL_ASSERT(rtlpriv->dm.packet_count == before + 1,
               "frame of our BSS not counted (packet_count %u)", rtlpriv->dm.packet_count);
  HEGEL_ASSERT(rtlpriv->dm.cfo_tail[0] == c0 && rtlpriv->dm.cfo_tail[1] == c1,
               "PHY reported CFO %d / %d, dm.cfo_tail holds %d / %d", c0, c1,
               rtlpriv->dm.cfo_tail[0], rtlpriv->dm.cfo_tail[1]);
  rh_free(hw);
}

static int khz(int tail)
{
  return (tail * 3125) / 1280;
}

/* Linked, 2T2R, a new packet since the last tick, no "large jump" hold. */
static void atc_setup(struct rtl_priv *rtlpriv, int cap)
{
  struct rtl_dm *dm = rtl_dm(rtlpriv);

  rtlpriv->mac80211.link_state = MAC80211_LINKED;
  rtlpriv->phy.rf_type = RF_2T2R;
  dm->crystal_cap = cap;
  dm->cfo_threshold = CFO_THRESHOLD_XTAL;
  dm->is_freeze = false;
  dm->large_cfo_hit = true;
  dm->packet_count_pre = 0;
  dm->packet_count = 1;
}

static void test_atc_direction(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_dm *dm = rtl_dm(rtlpriv);
  int cap = hegel_draw_int(tc, 0, 0x3f);
  int t0 = hegel_draw_int(tc, -128, 127);
  int t1 = hegel_draw_int(tc, -128, 127);
  int ave = (khz(t0) + khz(t1)) >> 1;
  u32 reg;

  atc_setup(rtlpriv, cap);
  dm->cfo_tail[0] = t0;
  dm->cfo_tail[1] = t1;
  rh_bb[REG_MAC_PHY_CTRL / 4] = ((u32)(cap | (cap << 6))) << 12;
  rtl92ee_dm_dynamic_atc_switch(hw);
  HEGEL_ASSERT(dm->crystal_cap >= 0 && dm->crystal_cap <= 0x3f, "crystal cap %d out of range",
               dm->crystal_cap);
  HEGEL_ASSERT(dm->crystal_cap == cap || (dm->crystal_cap > cap) == (ave > 0),
               "CFO average %d kHz (tails %d, %d): crystal cap %d -> %d", ave, t0, t1, cap,
               dm->crystal_cap);
  reg = (rh_bb[REG_MAC_PHY_CTRL / 4] >> 12) & 0xfff;
  HEGEL_ASSERT(reg == (u32)(dm->crystal_cap | (dm->crystal_cap << 6)),
               "REG_MAC_PHY_CTRL[23:12] = 0x%x for crystal cap %d", reg, dm->crystal_cap);
  rh_free(hw);
}

static void test_atc_end_to_end(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_dm *dm = rtl_dm(rtlpriv);
  u8 *buf = hegel_alloc(tc, RXBUF);
  int cap = hegel_draw_int(tc, 1, 0x3e);
  int neg = hegel_draw_bool(tc);
  /* |CFO| >= 16 steps on both paths: >= 39 kHz, past every threshold */
  int a = hegel_draw_int(tc, 16, 127);
  int b = hegel_draw_int(tc, 16, 127);
  s8 c0 = (s8)(neg ? -a : a), c1 = (s8)(neg ? -b : b);
  char note[96];

  atc_setup(rtlpriv, cap);
  dm->packet_count = 0;            /* feed_frame counts the packet */
  feed_frame(hw, buf, c0, c1);
  snprintf(note, sizeof note, "PHY CFO %d / %d, dm.cfo_tail %d / %d, cap %d", c0, c1,
           dm->cfo_tail[0], dm->cfo_tail[1], cap);
  hegel_note(tc, note);
  rtl92ee_dm_dynamic_atc_switch(hw);
  if (neg)
    HEGEL_ASSERT(dm->crystal_cap <= cap, "negative CFO (%d, %d) raised crystal cap %d -> %d",
                 c0, c1, cap, dm->crystal_cap);
  else
    HEGEL_ASSERT(dm->crystal_cap >= cap, "positive CFO (%d, %d) lowered crystal cap %d -> %d",
                 c0, c1, cap, dm->crystal_cap);
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_cfo_tail_signed, 500);
  rc |= hegel_run_test_result_n(test_atc_direction, 1000);
  rc |= hegel_run_test_result_n(test_atc_end_to_end, 500);
  return rc;
}
