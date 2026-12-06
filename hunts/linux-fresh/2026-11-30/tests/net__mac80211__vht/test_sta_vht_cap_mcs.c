/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_vht_cap_ie_to_sta_vht_cap()
** Property:  the station's stored MCS maps are the peer's, restricted to
**            ours, stream by stream and in the crossed direction: what the
**            peer may transmit is limited by what we receive, what the peer
**            receives by what we transmit.  With "how much a subfield
**            supports" as a number (none < MCS 0-7 < 0-8 < 0-9):
**              result.tx[i] = min (peer.tx[i], own.rx[i])
**              result.rx[i] = min (peer.rx[i], own.tx[i])
**            rx_highest / tx_highest are the peer's (tx_highest without the
**            Extended NSS BW bit unless the hw supports it); VHT ends up
**            supported exactly when some stream is left in result.rx; our
**            own capabilities (the band's, passed const) are not modified
** Contract:  include/net/mac80211.h:2629 "@vht_cap: VHT capabilities of this
**            STA; restricted to our own capabilities"; vht.c:237 "Copy peer
**            MCS info", :248 "but also restrict MCSes", :287-295 (an Rx map
**            with no stream at all is not a VHT station); consumers
**            rate.c:816 and sta_info.c:3593 read result.rx as "what we may
**            send"
** Inputs:    peer element: any 12 bytes (received from the air), in a heap
**            block of exactly its size; optional second element (the BSS's,
**            mlme.c:6154); our caps: any cap word, any MCS maps; no user
**            overrides; station / AP / IBSS / mesh interface; TDLS or not;
**            with or without a band; hw Extended NSS BW flag either way
** Would catch: rx and tx crossed the wrong way; "not supported" (3) compared
**            as the largest value; a wrong shift mixing two streams; the
**            ext-NSS bit leaking to drivers that do not handle it; a read
**            past the 12-byte element (ASan)
** Artifact risk: none known (hw flag and TDLS flag are plain bits in the
**            shim, read by the same expressions as in the kernel) */

#include "hegel_c.h"
#include "common.h"

static void
prop_sta_cap_mcs (hegel_testcase *tc)
{
  struct vht_env                   e;
  struct ieee80211_sta_vht_cap     own, own_before;
  struct ieee80211_vht_cap *       ie;
  struct ieee80211_vht_cap *       ie2 = NULL;
  struct ieee80211_supported_band *sband = NULL;
  const struct ieee80211_sta_vht_cap *res;
  bool ext_nss = hegel_draw_bool (tc);
  bool any_rx = false;
  u16  peer_rx, peer_tx, own_rx, own_tx, res_rx, res_tx, want_tx_highest;
  int  i;

  vht_env_init (&e, gen_iftype (tc));
  if (ext_nss)
    e.local.hw.flags[0] |= 1UL << IEEE80211_HW_SUPPORTS_VHT_EXT_NSS_BW;
  if (hegel_draw_bool (tc))
    e.sta._flags |= 1UL << WLAN_STA_TDLS_PEER;
  if (hegel_draw_bool (tc))
    sband = vht_env_band (&e);
  e.pub.ht_cap.ht_supported = true;

  gen_own_cap (tc, &own, false);
  memcpy (&own_before, &own, sizeof (own));
  ie = gen_peer_ie (tc, false);
  if (hegel_draw_bool (tc))
    ie2 = gen_peer_ie (tc, false);

  peer_rx = le16_to_cpu (ie->supp_mcs.rx_mcs_map);
  peer_tx = le16_to_cpu (ie->supp_mcs.tx_mcs_map);
  own_rx = le16_to_cpu (own.vht_mcs.rx_mcs_map);
  own_tx = le16_to_cpu (own.vht_mcs.tx_mcs_map);
  want_tx_highest = le16_to_cpu (ie->supp_mcs.tx_highest);
  if (!ext_nss)
    want_tx_highest &= (u16) ~IEEE80211_VHT_EXT_NSS_BW_CAPABLE;

  ieee80211_vht_cap_ie_to_sta_vht_cap (&e.sdata, sband, &own, ie, ie2, &e.link_sta);

  res = &e.pub.vht_cap;
  res_rx = le16_to_cpu (res->vht_mcs.rx_mcs_map);
  res_tx = le16_to_cpu (res->vht_mcs.tx_mcs_map);

  for (i = 0; i < 8; i++) {
    unsigned p_tx = mcs_level (mcs_field (peer_tx, i));
    unsigned p_rx = mcs_level (mcs_field (peer_rx, i));
    unsigned o_tx = mcs_level (mcs_field (own_tx, i));
    unsigned o_rx = mcs_level (mcs_field (own_rx, i));
    unsigned want_tx = p_tx < o_rx ? p_tx : o_rx;
    unsigned want_rx = p_rx < o_tx ? p_rx : o_tx;

    HEGEL_ASSERT_EQ (mcs_level (mcs_field (res_tx, i)), want_tx,
                     "stream %d: peer tx level %u, our rx level %u (0 = none, 3 = MCS 0-9); "
                     "maps peer_tx 0x%04x own_rx 0x%04x result_tx 0x%04x",
                     i + 1, p_tx, o_rx, peer_tx, own_rx, res_tx);
    HEGEL_ASSERT_EQ (mcs_level (mcs_field (res_rx, i)), want_rx,
                     "stream %d: peer rx level %u, our tx level %u (0 = none, 3 = MCS 0-9); "
                     "maps peer_rx 0x%04x own_tx 0x%04x result_rx 0x%04x",
                     i + 1, p_rx, o_tx, peer_rx, own_tx, res_rx);
    if (want_rx > 0)
      any_rx = true;
  }

  HEGEL_ASSERT_EQ (le16_to_cpu (res->vht_mcs.rx_highest),
                   le16_to_cpu (ie->supp_mcs.rx_highest), "rx_highest is not the peer's");
  HEGEL_ASSERT_EQ (le16_to_cpu (res->vht_mcs.tx_highest), want_tx_highest,
                   "tx_highest (hw ext NSS BW support: %d)", (int) ext_nss);
  HEGEL_ASSERT_EQ (res->vht_supported, any_rx,
                   "vht_supported with result rx map 0x%04x", res_rx);
  HEGEL_ASSERT_BYTES_EQ (&own, &own_before, sizeof (own), "our own caps were modified");

  free (ie2);
  free (ie);
}

int
main (void)
{
  hegel_run_test_n (prop_sta_cap_mcs, 3000);
  return 0;
}
