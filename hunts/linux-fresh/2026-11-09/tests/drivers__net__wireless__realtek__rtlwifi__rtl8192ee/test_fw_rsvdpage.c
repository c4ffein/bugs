/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_set_fw_rsvdpagepkt(): stamps the station's MAC address and BSSID
** into the 1 KiB reserved-page template (beacon / ps-poll / null /
** probe-resp / QoS-null / BT-QoS-null, at 128-byte pages 0, 2, 3, 4, 6, 7),
** sends the whole blob to the firmware, and on success sends an H2C
** RSVDPAGE command carrying the page locations.
**
** Model (per page, 802.11 header addresses at offsets 4 / 10 / 16, and the
** ps-poll's BSSID / TA at 4 / 10, its AID at 2 with the top two bits set):
**   page0  beacon:   addr2 = MAC, addr3 = BSSID
**   page2  ps-poll:  AID = assoc_id | 0xc000, BSSID, TA = MAC
**   page3  null:     addr1 = BSSID, addr2 = MAC, addr3 = BSSID
**   page4  proberesp:addr1 = BSSID, addr2 = MAC, addr3 = BSSID
**   page6  qos-null: addr1 = BSSID, addr2 = MAC, addr3 = BSSID
**   page7  bt-qos:   addr1 = BSSID, addr2 = MAC, addr3 = BSSID
** The transmitted blob is 1024 bytes.  The H2C (sent iff the packet send
** succeeded) has id RSVDPAGE, length 5, and page-location bytes
** [loc_probe, loc_pspoll, loc_null, loc_qos, loc_btqos] = [4, 2, 3, 6, 7]. */
#include "extra_fw.h"

#define PGSZ 128

static void chk_addr(hegel_testcase *tc, const char *what, const u8 *pkt, int page, int off,
                     const u8 *want)
{
  const u8 *p = pkt + page * PGSZ + off;

  (void)tc;
  HEGEL_ASSERT(!memcmp(p, want, ETH_ALEN), "%s (page %d off %d): %02x%02x%02x%02x%02x%02x "
               "!= %02x%02x%02x%02x%02x%02x", what, page, off, p[0], p[1], p[2], p[3], p[4],
               p[5], want[0], want[1], want[2], want[3], want[4], want[5]);
}

static void test_rsvdpage(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = fw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_mac *mac = rtl_mac(rtlpriv);
  u8 macaddr[ETH_ALEN], bssid[ETH_ALEN];
  bool send_ok = HEGEL_DRAW_BOOL();
  const u8 *pkt = fw_cmd_pkt;
  u8 out[7], id;
  bool h2c_sent;

  fw_arm_h2c(hw);
  hegel_draw_bytes(tc, ETH_ALEN, ETH_ALEN, macaddr, ETH_ALEN);
  hegel_draw_bytes(tc, ETH_ALEN, ETH_ALEN, bssid, ETH_ALEN);
  memcpy(mac->mac_addr, macaddr, ETH_ALEN);
  memcpy(mac->bssid, bssid, ETH_ALEN);
  mac->assoc_id = (u16)hegel_draw_int(tc, 0, 0x3fff);
  fw_cmd_send_ok = send_ok;

  rtl92ee_set_fw_rsvdpagepkt(hw, false);

  HEGEL_ASSERT(fw_cmd_pkt_n == 1, "%d packets sent", fw_cmd_pkt_n);
  HEGEL_ASSERT(fw_cmd_pkt_len == 1024, "reserved-page blob length %u, expected 1024",
               fw_cmd_pkt_len);

  chk_addr(tc, "beacon addr2", pkt, 0, 10, macaddr);
  chk_addr(tc, "beacon addr3", pkt, 0, 16, bssid);
  chk_addr(tc, "pspoll bssid", pkt, 2, 4, bssid);
  chk_addr(tc, "pspoll ta", pkt, 2, 10, macaddr);
  {
    u16 aid = (u16)(pkt[2 * PGSZ + 2] | (pkt[2 * PGSZ + 3] << 8));
    HEGEL_ASSERT(aid == (u16)(mac->assoc_id | 0xc000), "pspoll AID 0x%x, expected 0x%x", aid,
                 (u16)(mac->assoc_id | 0xc000));
  }
  {
    int pages[4] = { 3, 4, 6, 7 };
    const char *nm[4] = { "null", "probersp", "qosnull", "btqosnull" };
    int i;

    for (i = 0; i < 4; i++) {
      char w[24];
      snprintf(w, sizeof w, "%s addr1", nm[i]);
      chk_addr(tc, w, pkt, pages[i], 4, bssid);
      snprintf(w, sizeof w, "%s addr2", nm[i]);
      chk_addr(tc, w, pkt, pages[i], 10, macaddr);
      snprintf(w, sizeof w, "%s addr3", nm[i]);
      chk_addr(tc, w, pkt, pages[i], 16, bssid);
    }
  }

  /* A sent H2C advances last_hmeboxnum from 0 to 1 (fw_arm_h2c set it 0). */
  h2c_sent = rtl_hal(rtlpriv)->last_hmeboxnum != 0;
  if (send_ok) {
    HEGEL_ASSERT(h2c_sent, "no H2C sent after a successful page download");
    id = fw_decode_h2c(out);
    HEGEL_ASSERT(id == H2C_92E_RSVDPAGE, "H2C id 0x%x", id);
    HEGEL_ASSERT(out[0] == 4 && out[1] == 2 && out[2] == 3 && out[3] == 6 && out[4] == 7,
                 "page locations %u %u %u %u %u, expected 4 2 3 6 7", out[0], out[1], out[2],
                 out[3], out[4]);
  } else {
    HEGEL_ASSERT(!h2c_sent, "H2C sent although the page download failed");
  }
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_rsvdpage, 1000);
  return 0;
}
