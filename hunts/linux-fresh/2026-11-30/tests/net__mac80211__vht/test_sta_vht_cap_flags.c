/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_vht_cap_ie_to_sta_vht_cap()
** Property:  every capability bit stored for the station is one the peer
**            announced, kept only when we have the matching capability on
**            our side of the link, and kept whenever we do:
**              short GI 80 / 160           <- we have the same bit
**              peer SU beamformer, sounding dimensions <- we are SU beamformee
**              peer SU beamformee, beamformee STS      <- we are SU beamformer
**              peer MU beamformee          <- we are MU beamformer
**              peer MU beamformer          <- we are MU beamformee
**              peer Rx STBC                <- we have Tx STBC
**              peer Tx STBC                <- we have some Rx STBC
**              extended NSS BW             <- the hw flag
**            and the bits that describe only the peer (Rx LDPC, TXOP PS,
**            +HTC-VHT, A-MPDU exponent, link adaptation, antenna patterns)
**            are the peer's as sent
** Contract:  include/net/mac80211.h:2629 "@vht_cap: VHT capabilities of this
**            STA; restricted to our own capabilities"; vht.c:177 "take some
**            capabilities as-is", :207 "symmetric capabilities", :241
**            "copy EXT_NSS_BW Support value or remove the capability"
** Inputs:    peer element: any 12 bytes with stream 1 supported (so the
**            element is not rejected, vht.c:296); our caps: any cap word,
**            stream 1 supported; no user overrides
** Would catch: beamformer / beamformee (or MU, or STBC) paired the wrong way
**            round; a peer bit kept although we lack our half; a bit the
**            peer never sent appearing in the station's caps
** Artifact risk: the pairing table below is this test's reading of which
**            capability needs which; the max MPDU and channel width fields
**            are left to test_sta_vht_cap_amsdu.c and _width.c */

#include "hegel_c.h"
#include "common.h"

struct cap_pair {
  u32          peer_bits;       /* kept from the peer's element ...         */
  u32          own_needs;       /* ... iff we have any of these             */
  const char * what;
};

static const struct cap_pair pairs[] = {
  { IEEE80211_VHT_CAP_SHORT_GI_80, IEEE80211_VHT_CAP_SHORT_GI_80, "short GI 80" },
  { IEEE80211_VHT_CAP_SHORT_GI_160, IEEE80211_VHT_CAP_SHORT_GI_160, "short GI 160" },
  { IEEE80211_VHT_CAP_SU_BEAMFORMER_CAPABLE | IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_MASK,
    IEEE80211_VHT_CAP_SU_BEAMFORMEE_CAPABLE, "peer SU beamformer + sounding dimensions" },
  { IEEE80211_VHT_CAP_SU_BEAMFORMEE_CAPABLE | IEEE80211_VHT_CAP_BEAMFORMEE_STS_MASK,
    IEEE80211_VHT_CAP_SU_BEAMFORMER_CAPABLE, "peer SU beamformee + beamformee STS" },
  { IEEE80211_VHT_CAP_MU_BEAMFORMEE_CAPABLE, IEEE80211_VHT_CAP_MU_BEAMFORMER_CAPABLE,
    "peer MU beamformee" },
  { IEEE80211_VHT_CAP_MU_BEAMFORMER_CAPABLE, IEEE80211_VHT_CAP_MU_BEAMFORMEE_CAPABLE,
    "peer MU beamformer" },
  { IEEE80211_VHT_CAP_RXSTBC_MASK, IEEE80211_VHT_CAP_TXSTBC, "peer Rx STBC" },
  { IEEE80211_VHT_CAP_TXSTBC, IEEE80211_VHT_CAP_RXSTBC_MASK, "peer Tx STBC" },
};

static void
prop_sta_cap_flags (hegel_testcase *tc)
{
  const u32 peer_only = IEEE80211_VHT_CAP_RXLDPC | IEEE80211_VHT_CAP_VHT_TXOP_PS
                        | IEEE80211_VHT_CAP_HTC_VHT
                        | IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_MASK
                        | IEEE80211_VHT_CAP_VHT_LINK_ADAPTATION_VHT_MRQ_MFB
                        | IEEE80211_VHT_CAP_RX_ANTENNA_PATTERN
                        | IEEE80211_VHT_CAP_TX_ANTENNA_PATTERN;
  struct vht_env               e;
  struct ieee80211_sta_vht_cap own;
  struct ieee80211_vht_cap *   ie;
  bool   ext_nss = hegel_draw_bool (tc);
  u32    peer, got;
  size_t i;

  vht_env_init (&e, gen_iftype (tc));
  if (ext_nss)
    e.local.hw.flags[0] |= 1UL << IEEE80211_HW_SUPPORTS_VHT_EXT_NSS_BW;
  e.pub.ht_cap.ht_supported = true;

  gen_own_cap (tc, &own, true);
  ie = gen_peer_ie (tc, true);
  peer = le32_to_cpu (ie->vht_cap_info);

  ieee80211_vht_cap_ie_to_sta_vht_cap (&e.sdata, vht_env_band (&e), &own, ie, NULL,
                                       &e.link_sta);

  HEGEL_ASSERT (e.pub.vht_cap.vht_supported,
                "VHT rejected although both sides support stream 1");
  got = e.pub.vht_cap.cap;

  for (i = 0; i < sizeof (pairs) / sizeof (pairs[0]); i++) {
    u32 want = (own.cap & pairs[i].own_needs) ? (peer & pairs[i].peer_bits) : 0;

    HEGEL_ASSERT_EQ (got & pairs[i].peer_bits, want,
                     "%s: peer 0x%08x, ours 0x%08x, stored 0x%08x",
                     pairs[i].what, peer, own.cap, got);
  }

  HEGEL_ASSERT_EQ (got & peer_only, peer & peer_only,
                   "peer-only bits: peer 0x%08x, stored 0x%08x", peer, got);
  HEGEL_ASSERT_EQ (got & IEEE80211_VHT_CAP_EXT_NSS_BW_MASK,
                   ext_nss ? (peer & IEEE80211_VHT_CAP_EXT_NSS_BW_MASK) : 0u,
                   "extended NSS BW (hw support %d): peer 0x%08x, stored 0x%08x",
                   (int) ext_nss, peer, got);

  free (ie);
}

int
main (void)
{
  hegel_run_test_n (prop_sta_cap_flags, 3000);
  return 0;
}
