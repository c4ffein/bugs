/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_set_key(): which security-CAM operations a key install / delete
** turns into.  The CAM layer is a recording stub (extra_hw.h).
**
** Generated: interface mode, use_defaultkey, the stored key lengths
** (key_len[0..4] zero = "delete"), key index 0..3 (the core rejects > 3),
** group / WEP / clear-all flags, the encryption algorithm (including
** unknown ones), the peer address, the free CAM entry the CAM layer offers.
**
** Model (the code's documented intent):
**   clear_all: entries 0..4 marked invalid and emptied, key_buf / key_len
**   0..4 zeroed; nothing else.
**   otherwise, algorithm WEP40/WEP104/TKIP/AES -> the CAM code, unknown ->
**   TKIP; WEP or default-key: entry = key index, address 00..00:<index>;
**   group: entry = key index, broadcast address; pairwise: entry 4 in
**   station / ad-hoc mode, the CAM layer's free entry in AP / mesh mode
**   (none if it is >= 32: nothing is written), key index 0.
**   key_len of that key index 0 -> delete (AP / mesh also drop the peer),
**   else add (ad-hoc group keys also install the pairwise slot 4 for our
**   own address).
** Every ADD names an entry < TOTAL_CAM_ENTRY and key material inside
** rtlpriv->sec.key_buf. */
#include "extra_hw.h"

static const enum nl80211_iftype opmodes[] = { NL80211_IFTYPE_STATION, NL80211_IFTYPE_AP,
                                               NL80211_IFTYPE_ADHOC, NL80211_IFTYPE_MESH_POINT };

static struct hw_cam_call want[HW_CAM_MAX];
static int nwant;

static struct hw_cam_call *expect(enum hw_cam_op op, const u8 *mac)
{
  struct hw_cam_call *c = &want[nwant++];

  memset(c, 0, sizeof *c);
  c->op = op;
  if (mac) {
    memcpy(c->mac, mac, ETH_ALEN);
    c->has_mac = 1;
  }
  return c;
}

static void test_set_key(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = hw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_security *sec = &rtlpriv->sec;
  struct rtl_mac *mac = rtl_mac(rtlpriv);
  enum nl80211_iftype op = opmodes[hegel_draw_int(tc, 0, 3)];
  u32 ki = (u32)hegel_draw_int(tc, 0, 3);
  bool is_group = HEGEL_DRAW_BOOL();
  bool is_wep = HEGEL_DRAW_BOOL();
  bool clear_all = hegel_draw_int(tc, 0, 5) == 0;
  u8 enc = (u8)hegel_draw_int(tc, 0, 7);
  u8 peer[ETH_ALEN], addr[ETH_ALEN] = { 0 };
  static const u8 bcast[ETH_ALEN] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
  u32 entry, kidx, cam_enc;
  bool pairwise = false;
  int i;

  mac->opmode = op;
  sec->use_defaultkey = HEGEL_DRAW_BOOL();
  for (i = 0; i < KEY_BUF_SIZE; i++) {
    sec->key_len[i] = HEGEL_DRAW_BOOL() ? (u8)hegel_draw_int(tc, 1, 32) : 0;
    memset(sec->key_buf[i], 0x40 + i, MAX_KEY_LEN);
  }
  hegel_draw_bytes(tc, ETH_ALEN, ETH_ALEN, peer, ETH_ALEN);
  hw_cam_free_entry = (u8)hegel_draw_int(tc, 0, 40);
  memset(rtl_efuse(rtlpriv)->dev_addr, 0x22, ETH_ALEN);

  rtl92ee_set_key(hw, ki, peer, is_group, enc, is_wep, clear_all);

  nwant = 0;
  if (clear_all) {
    for (i = 0; i < 5; i++) {
      expect(CAM_OP_MARK_INVALID, NULL)->entry = (u32)i;
      expect(CAM_OP_EMPTY, NULL)->entry = (u32)i;
      HEGEL_ASSERT(sec->key_len[i] == 0, "clear_all left key_len[%d] = %u", i, sec->key_len[i]);
      HEGEL_ASSERT(sec->key_buf[i][0] == 0 && sec->key_buf[i][MAX_KEY_LEN - 1] == 0,
                   "clear_all left key_buf[%d] non-zero", i);
    }
  } else {
    switch (enc) {
    case WEP40_ENCRYPTION: cam_enc = CAM_WEP40; break;
    case WEP104_ENCRYPTION: cam_enc = CAM_WEP104; break;
    case TKIP_ENCRYPTION: cam_enc = CAM_TKIP; break;
    case AESCCMP_ENCRYPTION: cam_enc = CAM_AES; break;
    default: cam_enc = CAM_TKIP; break;
    }
    kidx = ki;
    if (is_wep || sec->use_defaultkey) {
      addr[5] = (u8)ki;
      entry = ki;
    } else if (is_group) {
      memcpy(addr, bcast, ETH_ALEN);
      entry = ki;
    } else {
      if (op == NL80211_IFTYPE_AP || op == NL80211_IFTYPE_MESH_POINT) {
        expect(CAM_OP_GET_FREE, peer);
        entry = hw_cam_free_entry;
      } else {
        entry = CAM_PAIRWISE_KEY_POSITION;
      }
      memcpy(addr, peer, ETH_ALEN);
      kidx = PAIRWISE_KEYIDX;
      pairwise = true;
    }
    if (entry >= TOTAL_CAM_ENTRY) {
      /* no free entry: nothing more */
    } else if (sec->key_len[kidx] == 0) {
      if (op == NL80211_IFTYPE_AP || op == NL80211_IFTYPE_MESH_POINT)
        expect(CAM_OP_DEL, peer);
      expect(CAM_OP_DELETE_ONE, peer)->key_id = entry;
    } else {
      struct hw_cam_call *c;

      if (!pairwise && op == NL80211_IFTYPE_ADHOC) {
        c = expect(CAM_OP_ADD, rtl_efuse(rtlpriv)->dev_addr);
        c->key_id = PAIRWISE_KEYIDX;
        c->entry = CAM_PAIRWISE_KEY_POSITION;
        c->enc = cam_enc;
        c->key = sec->key_buf[entry];
      }
      c = expect(CAM_OP_ADD, addr);
      c->key_id = kidx;
      c->entry = entry;
      c->enc = cam_enc;
      c->key = sec->key_buf[pairwise ? kidx : entry];
    }
  }

  HEGEL_ASSERT(hw_cam_n == nwant, "%d CAM calls, expected %d (op %d ki %u group %d wep %d "
               "defkey %d clear %d)", hw_cam_n, nwant, op, ki, is_group, is_wep,
               sec->use_defaultkey, clear_all);
  for (i = 0; i < nwant; i++) {
    struct hw_cam_call *g = &hw_cam_log[i], *w = &want[i];

    HEGEL_ASSERT(g->op == w->op, "CAM call %d: op %d, expected %d", i, g->op, w->op);
    HEGEL_ASSERT(g->has_mac == w->has_mac && (!w->has_mac || !memcmp(g->mac, w->mac, ETH_ALEN)),
                 "CAM call %d (op %d): wrong address", i, g->op);
    HEGEL_ASSERT(g->entry == w->entry && g->key_id == w->key_id && g->enc == w->enc,
                 "CAM call %d (op %d): entry %u key %u enc %u, expected %u %u %u", i, g->op,
                 g->entry, g->key_id, g->enc, w->entry, w->key_id, w->enc);
    if (g->op == CAM_OP_ADD) {
      HEGEL_ASSERT(g->entry < TOTAL_CAM_ENTRY, "ADD to CAM entry %u", g->entry);
      HEGEL_ASSERT(g->key == w->key, "CAM call %d: key material from the wrong slot", i);
      HEGEL_ASSERT(g->default_key == CAM_CONFIG_NO_USEDK, "ADD default_key %u", g->default_key);
    }
  }
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_set_key, 1000);
  return 0;
}
