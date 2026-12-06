/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_vht_cap_ie_to_sta_vht_cap(),
**            the "Supported Channel Width Set" field (vht.c:192-205)
** Property:  the width set stored for the station is what BOTH sides
**            support.  The field is a number where each value includes the
**            one below: 0 = up to 80 MHz, 1 = also 160 MHz, 2 = also 160 and
**            80+80 MHz.  So stored = min (ours, peer's); in particular when
**            we support 160 MHz (1) and the peer supports 160 and 80+80 (2),
**            the station must still be recorded as 160 MHz capable
** Contract:  include/net/mac80211.h:2629 "restricted to our own
**            capabilities"; include/linux/ieee80211-vht.h
**            IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_160MHZ (0x4, value 1) and
**            _160_80PLUS80MHZ (0x8, value 2); the consumer
**            ieee80211_sta_bw_capability (sta_info.c:3729) treats either
**            value as "can receive 160 MHz" and 0 as 80 MHz
** Inputs:    our width set 0..2 and the peer's 0..2 (3 is reserved), all
**            other bits of both any; stream 1 supported on both sides; hw
**            without Extended NSS BW support, so the field has its plain
**            meaning; no user overrides
** Would catch: bit tests on a field that is a number (0x8 & 0x4 == 0): a
**            160-only device talking to a 160 + 80+80 peer is limited to
**            80 MHz although both ends can do 160
** Artifact risk: 80+80 without 160 cannot be expressed in the field, so
**            min() is the intersection for every pair drawn here; the test
**            does not draw the reserved value 3.  Expected red at
**            (ours 1, peer 2), from reading vht.c:194-197. */

#include "hegel_c.h"
#include "common.h"

static void
prop_sta_cap_width (hegel_testcase *tc)
{
  const u32 width_mask = IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_MASK;
  struct vht_env               e;
  struct ieee80211_sta_vht_cap own;
  struct ieee80211_vht_cap *   ie;
  unsigned own_w = (unsigned) hegel_draw_int (tc, 0, 2);
  unsigned peer_w = (unsigned) hegel_draw_int (tc, 0, 2);
  unsigned want = own_w < peer_w ? own_w : peer_w;
  unsigned got;
  u32      peer;

  vht_env_init (&e, gen_iftype (tc));
  e.pub.ht_cap.ht_supported = true;

  gen_own_cap (tc, &own, true);
  own.cap = (own.cap & ~width_mask) | (own_w << IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_SHIFT);

  ie = gen_peer_ie (tc, true);
  peer = (le32_to_cpu (ie->vht_cap_info) & ~width_mask)
         | (peer_w << IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_SHIFT);
  ie->vht_cap_info = cpu_to_le32 (peer);

  ieee80211_vht_cap_ie_to_sta_vht_cap (&e.sdata, vht_env_band (&e), &own, ie, NULL,
                                       &e.link_sta);

  HEGEL_ASSERT (e.pub.vht_cap.vht_supported,
                "VHT rejected although both sides support stream 1");
  got = chan_width_set (e.pub.vht_cap.cap);
  HEGEL_ASSERT_EQ (got, want,
                   "width set (0: 80, 1: +160, 2: +160 and 80+80): ours %u, peer %u, "
                   "stored 0x%08x", own_w, peer_w, e.pub.vht_cap.cap);

  free (ie);
}

int
main (void)
{
  hegel_run_test_n (prop_sta_cap_width, 1000);
  return 0;
}
