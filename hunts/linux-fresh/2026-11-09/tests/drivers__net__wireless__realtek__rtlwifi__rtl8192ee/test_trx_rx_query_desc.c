/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_rx_query_desc() on an arbitrary RX descriptor + frame buffer (what
** the hardware DMA'd into the receive buffer), with the real rtlwifi
** stats.c behind it (rx power / EVM percentages, signal scaling, the
** per-packet statistics update).
**
** Robustness: no out-of-bounds access (ASan) for any descriptor, with the
** buffer the driver always has (24-byte descriptor + up to 120 bytes of PHY
** status + 3 bytes of shift + an 802.11 header).
** Contract (field decoding): length = dword0[13:0], driver-info size =
** dword0[19:16] * 8, shift = dword0[25:24], CRC / ICV errors, decrypted =
** !swdec, rate = dword3[6:0], AMPDU = dword1[15], mac id = dword1[6:0], TSF
** low = dword5; is_cck iff the rate is 1/2/5.5/11M; FAILED_FCS_CRC iff CRC;
** MACTIME_START always; rx signal = recvsignalpower + 10.
** Ranges (with a PHY status): the percentages the PHY-status parser stores
** are percentages: pwdb_all, signal quality, signal strength in 0..100, the
** per-stream qualities in -1..100. */
#include "trx_tu.h"

#define RXBUF 256

static void test_rx_query_desc(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_mac *mac = rtl_mac(rtlpriv);
  struct rtl_stats st;
  struct ieee80211_rx_status rx;
  struct sk_buff skb;
  u8 *buf = hegel_alloc(tc, RXBUF);
  __le32 *d = (__le32 *)buf;
  u32 dw0, dw1, dw3, off;
  struct ieee80211_hdr *hdr;
  bool physt, crc, icv;
  u8 rate;
  int i;
  char note[160];

  memset(&st, 0, sizeof st);
  memset(&rx, 0, sizeof rx);
  memset(&skb, 0, sizeof skb);
  hegel_draw_bytes(tc, RXBUF, RXBUF, buf, RXBUF);
  dw0 = le32_to_cpu(d[0]);
  dw1 = le32_to_cpu(d[1]);
  dw3 = le32_to_cpu(d[3]);
  physt = dw0 & BIT(26);
  crc = dw0 & BIT(14);
  icv = dw0 & BIT(15);
  rate = dw3 & 0x7f;
  off = ((dw0 >> 16) & 0xf) * 8 + ((dw0 >> 24) & 3) + 24;
  hdr = (struct ieee80211_hdr *)(buf + off);

  /* sometimes the frame is from our BSS, so the matched-BSSID paths run */
  if (hegel_draw_bool(tc)) {
    u16 fc = le16_to_cpu(hdr->frame_control);
    const u8 *b = (fc & IEEE80211_FCTL_TODS) ? hdr->addr1 :
                  (fc & IEEE80211_FCTL_FROMDS) ? hdr->addr2 : hdr->addr3;
    memcpy(mac->bssid, b, ETH_ALEN);
  }
  rtlpriv->dm.rfpath_rxenable[0] = hegel_draw_bool(tc);
  rtlpriv->dm.rfpath_rxenable[1] = hegel_draw_bool(tc);
  rh_bb[(RFPGA0_XA_HSSIPARAMETER2 % RH_BB_SIZE) / 4] = hegel_draw_bool(tc) ? BIT(9) : 0;
  skb.head = buf;
  skb.data = buf;
  skb.len = RXBUF;

  snprintf(note, sizeof note, "dw0=0x%08x dw1=0x%08x dw3=0x%08x physt=%d hdr offset %u", dw0,
           dw1, dw3, physt, off);
  hegel_note(tc, note);

  HEGEL_ASSERT(rtl92ee_rx_query_desc(hw, &st, &rx, buf, &skb), "query_rx_desc returned false");

  HEGEL_ASSERT(st.length == (dw0 & 0x3fff), "length %u, dword0[13:0] = %u", st.length,
               dw0 & 0x3fff);
  HEGEL_ASSERT(st.rx_drvinfo_size == ((dw0 >> 16) & 0xf) * 8, "drvinfo size %u",
               st.rx_drvinfo_size);
  HEGEL_ASSERT(st.rx_bufshift == ((dw0 >> 24) & 3), "bufshift %u", st.rx_bufshift);
  HEGEL_ASSERT(st.crc == crc && st.icv == icv && st.hwerror == (crc || icv),
               "crc/icv/hwerror %u/%u/%u for dword0 0x%08x", st.crc, st.icv, st.hwerror, dw0);
  HEGEL_ASSERT(st.decrypted == !(dw0 & BIT(27)), "decrypted %u with swdec %d", st.decrypted,
               !!(dw0 & BIT(27)));
  HEGEL_ASSERT(st.rate == rate, "rate 0x%x, dword3[6:0] = 0x%x", st.rate, rate);
  HEGEL_ASSERT(st.isampdu == !!(dw1 & BIT(15)), "isampdu %d", st.isampdu);
  HEGEL_ASSERT(st.macid == (dw1 & 0x7f), "macid %u", st.macid);
  HEGEL_ASSERT(st.timestamp_low == le32_to_cpu(d[5]), "tsf low 0x%x", st.timestamp_low);
  HEGEL_ASSERT(st.is_cck == (rate <= DESC_RATE11M), "is_cck %d for rate 0x%x", st.is_cck, rate);
  HEGEL_ASSERT(!!(rx.flag & RX_FLAG_FAILED_FCS_CRC) == crc, "FCS flag %d, crc %d",
               !!(rx.flag & RX_FLAG_FAILED_FCS_CRC), crc);
  HEGEL_ASSERT(rx.flag & RX_FLAG_MACTIME_START, "MACTIME_START missing");
  HEGEL_ASSERT(rx.signal == (s8)(st.recvsignalpower + 10), "signal %d, recvsignalpower %d",
               rx.signal, st.recvsignalpower);
  HEGEL_ASSERT(rx.mactime == st.timestamp_low, "mactime");

  if (!physt)
    goto out;
  HEGEL_ASSERT(st.rx_pwdb_all <= 100, "pwdb_all %u > 100 (cck %d)", st.rx_pwdb_all, st.is_cck);
  HEGEL_ASSERT(st.signalquality <= 100, "signal quality %u > 100", st.signalquality);
  HEGEL_ASSERT(st.signalstrength <= 100, "signal strength %u > 100", st.signalstrength);
  for (i = 0; i < 2; i++)
    HEGEL_ASSERT(st.rx_mimo_signalquality[i] >= -1 && st.rx_mimo_signalquality[i] <= 100,
                 "stream %d quality %d", i, st.rx_mimo_signalquality[i]);
  HEGEL_ASSERT(st.recvsignalpower >= -110 && st.recvsignalpower <= 40,
               "recvsignalpower %d dBm out of the PHY's range", st.recvsignalpower);
out:
  rh_free(hw);
}

int main(void)
{
  return hegel_run_test_result_n(test_rx_query_desc, 1500);
}
