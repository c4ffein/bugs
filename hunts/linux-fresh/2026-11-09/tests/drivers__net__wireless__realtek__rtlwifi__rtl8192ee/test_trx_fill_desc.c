/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_tx_fill_desc() + rtl92ee_pre_fill_tx_bd_desc(): the TX descriptor
** and TX buffer descriptor the driver hands the hardware for one frame,
** checked field by field against a model of what the code means to write.
**
** Generated: frame type/subtype, ToDS/FromDS, more-fragments, sequence
** control, destination address; interface mode (station / AP / ad-hoc),
** link width (mac->bw_40, or the station's HT 20/40 capability), the tcb
** the rate-control core would hand over (rate, packet bandwidth, RTS/CTS,
** ratr index, mac id), special-data and RA-mask switches, AMPDU flag, the
** hardware key's cipher, the queue, the skb priority and length, the ring's
** write pointer.  Both descriptors start full of drawn garbage (the ring
** memory is reused).
**
** Model (from the code's intent, per field): offset 40; sequence number =
** seq_ctrl >> 4; first/last segment from the fragment number and the
** more-fragments bit (forced for control and null-data frames); queue
** select = beacon / management queue or the skb priority; data bandwidth
** 40 MHz iff the link is 40 MHz-capable and the tcb asks for 20/40, the
** sub-carrier 3 / the primary-channel offset / 0; RTS iff rts && !cts,
** CTS-to-self iff cts; AMPDU enable; security type per cipher; rate id /
** mac id per the RA-mask switch; broadcast/multicast bit; buffer address,
** packet size, buffer size; BD: segment 0 = 40-byte descriptor at
** ring.dma + wp * 64, PSB = ceil((len + 40) / 256), segment 1 = the frame.
** TX rate: the tcb's rate (11M for special data frames) — checked last,
** after every other field, because the descriptor's data_bw setter writes
** dword 4 bits 6:5, inside tx_rate (6:0), on 40 MHz links. */
#include "trx_tu.h"
#include "fields_check.h"

#define S(name) { #name, name, 0, 0, 0 }

enum { F_RATE, F_BW, F_SC, F_SEQ, F_OFFSET, F_FIRST, F_LAST, F_QSEL, F_MOREFRAG, F_BMC,
       F_AGG, F_MAXAGG, F_RTS, F_CTS2SELF, F_USERATE, F_SEC, F_RATEID, F_MACID, F_BUFADDR,
       F_PKTSIZE, F_BUFSIZE, F_RTSRATE, F_NFIELDS };

static struct fc_setter rd[F_NFIELDS] = {
  [F_RATE] = S(set_tx_desc_tx_rate),        [F_BW] = S(set_tx_desc_data_bw),
  [F_SC] = S(set_tx_desc_tx_sub_carrier),   [F_SEQ] = S(set_tx_desc_seq),
  [F_OFFSET] = S(set_tx_desc_offset),       [F_FIRST] = S(set_tx_desc_first_seg),
  [F_LAST] = S(set_tx_desc_last_seg),       [F_QSEL] = S(set_tx_desc_queue_sel),
  [F_MOREFRAG] = S(set_tx_desc_more_frag),  [F_BMC] = S(set_tx_desc_bmc),
  [F_AGG] = S(set_tx_desc_agg_enable),      [F_MAXAGG] = S(set_tx_desc_max_agg_num),
  [F_RTS] = S(set_tx_desc_rts_enable),      [F_CTS2SELF] = S(set_tx_desc_cts2self),
  [F_USERATE] = S(set_tx_desc_use_rate),    [F_SEC] = S(set_tx_desc_sec_type),
  [F_RATEID] = S(set_tx_desc_rate_id),      [F_MACID] = S(set_tx_desc_macid),
  [F_BUFADDR] = S(set_tx_desc_tx_buffer_address), [F_PKTSIZE] = S(set_tx_desc_pkt_size),
  [F_BUFSIZE] = S(set_tx_desc_tx_buffer_size), [F_RTSRATE] = S(set_tx_desc_rts_rate),
};

static u32 rdf(const __le32 *d, int f)
{
  return (d[rd[f].dw] & rd[f].mask) >> __builtin_ctz(rd[f].mask);
}

static const u32 ciphers[] = { 0, WLAN_CIPHER_SUITE_WEP40, WLAN_CIPHER_SUITE_WEP104,
                               WLAN_CIPHER_SUITE_TKIP, WLAN_CIPHER_SUITE_CCMP,
                               WLAN_CIPHER_SUITE_AES_CMAC };
static const u8 queues[] = { BK_QUEUE, BE_QUEUE, VI_QUEUE, VO_QUEUE, MGNT_QUEUE, HIGH_QUEUE };
static const enum nl80211_iftype modes[] = { NL80211_IFTYPE_STATION, NL80211_IFTYPE_AP,
                                             NL80211_IFTYPE_ADHOC };

#define CHECK(f, want) \
  HEGEL_ASSERT(rdf(desc, f) == (u32)(want), "desc field %s = 0x%x, expected 0x%x", \
               rd[f].name, rdf(desc, f), (u32)(want))

static void test_fill_desc(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_mac *mac = rtl_mac(rtlpriv);
  struct rtl_pci *pci = trx_pci(hw);
  struct rtl_tcb_desc tcb;
  struct ieee80211_sta *sta = NULL;
  struct ieee80211_key_conf key;
  struct ieee80211_tx_info *info;
  struct ieee80211_hdr *hdr;
  struct sk_buff skb;
  __le32 *desc, *bd;
  u8 *buf;
  u16 fc, seq_ctrl;
  unsigned int len;
  u8 q, prio, bw_40, fw_qsel;
  u32 cipher;
  bool firstseg, lastseg, mgmt, special, ampdu, sta_40;
  char note[200];

  memset(&tcb, 0, sizeof tcb);
  memset(&key, 0, sizeof key);
  memset(&skb, 0, sizeof skb);

  /* the frame */
  fc = (u16)(hegel_draw_int(tc, 0, 2) << 2) | (u16)(hegel_draw_int(tc, 0, 15) << 4);
  if (hegel_draw_bool(tc)) fc |= IEEE80211_FCTL_MOREFRAGS;
  if (hegel_draw_bool(tc)) fc |= IEEE80211_FCTL_TODS;
  if (hegel_draw_bool(tc)) fc |= IEEE80211_FCTL_FROMDS;
  seq_ctrl = (u16)hegel_draw_int(tc, 0, 0xffff);
  len = (unsigned int)hegel_draw_int(tc, 32, 2304);
  buf = hegel_alloc(tc, 64 + len);
  hdr = (struct ieee80211_hdr *)(buf + 64);
  hegel_draw_bytes(tc, 30, 30, (uint8_t *)hdr, 30);
  hdr->frame_control = cpu_to_le16(fc);
  hdr->seq_ctrl = cpu_to_le16(seq_ctrl);
  skb.head = buf;
  skb.data = buf + 64;
  skb.len = len;
  prio = (u8)hegel_draw_int(tc, 0, 7);
  skb.priority = prio;
  info = IEEE80211_SKB_CB(&skb);
  ampdu = hegel_draw_bool(tc);
  info->flags = ampdu ? IEEE80211_TX_CTL_AMPDU : 0;
  cipher = ciphers[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(ciphers) - 1)];
  if (cipher) {
    key.cipher = cipher;
    info->control.hw_key = &key;
  }

  /* the link */
  mac->opmode = modes[hegel_draw_int(tc, 0, 2)];
  mac->bw_40 = (u8)hegel_draw_int(tc, 0, 1);
  mac->cur_40_prime_sc = (u8)hegel_draw_int(tc, 0, 2);
  mac->rdg_en = hegel_draw_bool(tc);
  sta_40 = false;
  if (hegel_draw_bool(tc)) {
    sta = hegel_alloc(tc, sizeof *sta);
    sta_40 = hegel_draw_bool(tc);
    sta->deflink.ht_cap.cap = sta_40 ? IEEE80211_HT_CAP_SUP_WIDTH_20_40 : 0;
    sta->deflink.ht_cap.ampdu_density = (u8)hegel_draw_int(tc, 0, 7);
  }
  special = hegel_draw_bool(tc);
  rtlpriv->ra.is_special_data = special;
  rtlpriv->dm.useramask = hegel_draw_bool(tc);

  /* what the rate-control core hands over */
  tcb.hw_rate = (u8)hegel_draw_int(tc, DESC_RATE1M, DESC_RATEMCS15);
  tcb.packet_bw = (u8)hegel_draw_int(tc, 0, 1);
  tcb.rts_enable = hegel_draw_bool(tc);
  tcb.cts_enable = hegel_draw_bool(tc);
  tcb.rts_rate = (u8)hegel_draw_int(tc, DESC_RATE1M, DESC_RATE54M);
  tcb.rts_sc = hegel_draw_bool(tc);
  tcb.disable_ratefallback = hegel_draw_bool(tc);
  tcb.ratr_index = (u8)hegel_draw_int(tc, 0, 7);
  tcb.mac_id = (u8)hegel_draw_int(tc, 0, 127);

  /* the ring */
  q = queues[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(queues) - 1)];
  pci->tx_ring[q].dma = 0x10000000;
  pci->tx_ring[q].entries = TX_DESC_NUM_92E;
  pci->tx_ring[q].cur_tx_wp = (u16)hegel_draw_int(tc, 0, TX_DESC_NUM_92E - 1);
  desc = hegel_alloc(tc, TX_DESC_SIZE);
  bd = hegel_alloc(tc, sizeof(struct rtl_tx_buffer_desc));
  hegel_draw_bytes(tc, TX_DESC_SIZE, TX_DESC_SIZE, (uint8_t *)desc, TX_DESC_SIZE);
  hegel_draw_bytes(tc, (int)sizeof(struct rtl_tx_buffer_desc),
                   (int)sizeof(struct rtl_tx_buffer_desc), (uint8_t *)bd,
                   (int)sizeof(struct rtl_tx_buffer_desc));

  snprintf(note, sizeof note,
           "fc=0x%04x seq_ctrl=0x%04x len=%u q=%u prio=%u opmode=%d mac.bw_40=%u sta=%s(40:%d) "
           "rate=0x%x packet_bw=%u rts=%d cts=%d special=%d cipher=0x%x",
           fc, seq_ctrl, len, q, prio, (int)mac->opmode, mac->bw_40, sta ? "yes" : "no",
           sta_40, tcb.hw_rate, tcb.packet_bw, tcb.rts_enable, tcb.cts_enable, special, cipher);
  hegel_note(tc, note);

  rtl92ee_tx_fill_desc(hw, hdr, (u8 *)desc, (u8 *)bd, info, sta, &skb, q, &tcb);

  /* the model */
  mgmt = ieee80211_is_mgmt(cpu_to_le16(fc));
  firstseg = (seq_ctrl & IEEE80211_SCTL_FRAG) == 0;
  lastseg = (fc & IEEE80211_FCTL_MOREFRAGS) == 0;
  if (ieee80211_is_nullfunc(cpu_to_le16(fc)) || ieee80211_is_ctl(cpu_to_le16(fc)))
    firstseg = lastseg = true;
  if (ieee80211_is_beacon(cpu_to_le16(fc)))
    fw_qsel = QSLT_BEACON;
  else if (mgmt || ieee80211_is_ctl(cpu_to_le16(fc)))
    fw_qsel = QSLT_MGNT;
  else
    fw_qsel = prio;
  if (mac->opmode == NL80211_IFTYPE_STATION)
    bw_40 = mac->bw_40;
  else
    bw_40 = sta ? sta_40 : 0;

  /* buffer descriptor */
  HEGEL_ASSERT(le32_get_bits(bd[0], GENMASK(13, 0)) == 40, "BD seg0 len %u, expected 40",
               le32_get_bits(bd[0], GENMASK(13, 0)));
  HEGEL_ASSERT(le32_get_bits(bd[0], GENMASK(30, 16)) == (len + 40 + 255) / 256,
               "BD PSB %u, expected ceil((%u + 40) / 256) = %u",
               le32_get_bits(bd[0], GENMASK(30, 16)), len, (len + 40 + 255) / 256);
  HEGEL_ASSERT(le32_to_cpu(bd[1]) ==
               (u32)(pci->tx_ring[q].dma + pci->tx_ring[q].cur_tx_wp * TX_DESC_SIZE),
               "BD seg0 address 0x%x, expected ring dma + wp * 64 = 0x%x", le32_to_cpu(bd[1]),
               (u32)(pci->tx_ring[q].dma + pci->tx_ring[q].cur_tx_wp * TX_DESC_SIZE));
  HEGEL_ASSERT(le32_get_bits(bd[4], GENMASK(15, 0)) == len, "BD seg1 len %u, expected %u",
               le32_get_bits(bd[4], GENMASK(15, 0)), len);
  HEGEL_ASSERT(le32_to_cpu(bd[5]) == (u32)(uintptr_t)skb.data,
               "BD seg1 address 0x%x, expected the frame's 0x%x", le32_to_cpu(bd[5]),
               (u32)(uintptr_t)skb.data);
  HEGEL_ASSERT(bd[2] == 0 && bd[6] == 0, "BD address-high words nonzero without dma64");

  /* every frame */
  CHECK(F_FIRST, firstseg);
  CHECK(F_LAST, lastseg);
  CHECK(F_MOREFRAG, !lastseg);
  CHECK(F_BUFADDR, (u32)(uintptr_t)skb.data);
  CHECK(F_PKTSIZE, len);
  CHECK(F_BUFSIZE, len);
  CHECK(F_RATEID, rtlpriv->dm.useramask ? tcb.ratr_index : 0xC + tcb.ratr_index);
  CHECK(F_MACID, rtlpriv->dm.useramask ? tcb.mac_id : tcb.ratr_index);
  if (is_multicast_ether_addr(ieee80211_get_DA(hdr)))
    CHECK(F_BMC, 1);

  if (!firstseg)
    return;
  /* first segment only */
  CHECK(F_OFFSET, USB_HWDESC_HEADER_LEN);
  CHECK(F_SEQ, (seq_ctrl & IEEE80211_SCTL_SEQ) >> 4);
  CHECK(F_QSEL, fw_qsel);
  CHECK(F_RTS, tcb.rts_enable && !tcb.cts_enable);
  CHECK(F_CTS2SELF, tcb.cts_enable);
  CHECK(F_RTSRATE, tcb.rts_rate);
  CHECK(F_USERATE, mgmt || special);
  if (ampdu) {
    CHECK(F_AGG, 1);
    CHECK(F_MAXAGG, 0x14);
  }
  if (cipher)
    CHECK(F_SEC, (cipher == WLAN_CIPHER_SUITE_CCMP) ? 3 :
                 (cipher == WLAN_CIPHER_SUITE_AES_CMAC) ? 0 : 1);
  CHECK(F_BW, (bw_40 && tcb.packet_bw == HT_CHANNEL_WIDTH_20_40) ? 1 : 0);
  CHECK(F_SC, bw_40 ? (tcb.packet_bw == HT_CHANNEL_WIDTH_20_40 ? 3 : mac->cur_40_prime_sc) : 0);
  /* last: the rate the hardware will transmit at */
  CHECK(F_RATE, (!mgmt && special) ? DESC_RATE11M : tcb.hw_rate);
}

int main(void)
{
  hegel_run_options o = { .test_cases = 1000, .report_multiple = 1 };

  fc_measure(rd, F_NFIELDS, TX_DESC_SIZE / 4);
  return hegel_run_test_with(test_fill_desc, &o);
}
