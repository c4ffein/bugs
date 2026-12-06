/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_vht_cap_ie_to_sta_vht_cap(),
**            the Maximum MPDU Length field and agg.max_amsdu_len
** Property:  the A-MSDU limit set for the station is the smallest of the
**            MPDU lengths everybody announced: ours, the peer's element and,
**            when given, the second copy of the peer's element (the BSS's
**            beacon / probe response).  Field values 0 / 1 / 2 mean 3895 /
**            7991 / 11454 octets.  The stored cap field is min (ours,
**            peer's); the limit is always one of the three lengths and
**            never above ours, whatever the peer sends (3 is reserved);
**            ieee80211_sta_recalc_aggregates() is then called once, for
**            this station
** Contract:  vht.c:304 "Work around the Cisco 9115 FW 17.3 bug by taking
**            the min of both reported MPDU lengths"; include/linux/
**            ieee80211-vht.h IEEE80211_MAX_MPDU_LEN_VHT_*; cfg.c:2687 "VHT
**            can override some HT caps such as the A-MSDU max length";
**            include/net/mac80211.h:2629 "restricted to our own
**            capabilities"
** Inputs:    our field 0..2 (what a driver can set); the peer's two fields
**            0..3 each (from the air, 3 reserved); second element present or
**            not; all other bits any; stream 1 supported on both sides
** Would catch: the second element ignored; max instead of min; the 7991
**            and 11454 cases swapped; a limit above what we can send when
**            the peer sends the reserved value; the aggregate limits not
**            recomputed after the change
** Artifact risk: ieee80211_sta_recalc_aggregates is a counting stub; the
**            test reads max_amsdu_len itself, which vht.c writes directly */

#include "hegel_c.h"
#include "common.h"

static const unsigned mpdu_len[3] = {
  IEEE80211_MAX_MPDU_LEN_VHT_3895,
  IEEE80211_MAX_MPDU_LEN_VHT_7991,
  IEEE80211_MAX_MPDU_LEN_VHT_11454,
};

static void
set_mpdu_field (struct ieee80211_vht_cap *ie, unsigned field)
{
  u32 info = le32_to_cpu (ie->vht_cap_info);

  info = (info & ~(u32) IEEE80211_VHT_CAP_MAX_MPDU_MASK) | field;
  ie->vht_cap_info = cpu_to_le32 (info);
}

static void
prop_sta_cap_amsdu (hegel_testcase *tc)
{
  struct vht_env               e;
  struct ieee80211_sta_vht_cap own;
  struct ieee80211_vht_cap *   ie;
  struct ieee80211_vht_cap *   ie2 = NULL;
  unsigned own_f = (unsigned) hegel_draw_int (tc, 0, 2);
  unsigned peer_f = (unsigned) hegel_draw_int (tc, 0, 3);
  unsigned peer2_f = 0;
  unsigned got_len, got_f;

  vht_env_init (&e, gen_iftype (tc));
  e.pub.ht_cap.ht_supported = true;
  e.pub.agg.max_amsdu_len = 1;          /* not a value the function sets */

  gen_own_cap (tc, &own, true);
  own.cap = (own.cap & ~(u32) IEEE80211_VHT_CAP_MAX_MPDU_MASK) | own_f;

  ie = gen_peer_ie (tc, true);
  set_mpdu_field (ie, peer_f);
  if (hegel_draw_bool (tc)) {
    ie2 = gen_peer_ie (tc, true);
    peer2_f = (unsigned) hegel_draw_int (tc, 0, 3);
    set_mpdu_field (ie2, peer2_f);
  }

  ieee80211_vht_cap_ie_to_sta_vht_cap (&e.sdata, vht_env_band (&e), &own, ie, ie2,
                                       &e.link_sta);

  HEGEL_ASSERT (e.pub.vht_cap.vht_supported,
                "VHT rejected although both sides support stream 1");
  got_len = e.pub.agg.max_amsdu_len;
  got_f = e.pub.vht_cap.cap & IEEE80211_VHT_CAP_MAX_MPDU_MASK;

  HEGEL_ASSERT (got_len == mpdu_len[0] || got_len == mpdu_len[1] || got_len == mpdu_len[2],
                "max_amsdu_len %u is not a VHT MPDU length", got_len);
  HEGEL_ASSERT_LE (got_len, mpdu_len[own_f],
                   "limit above our own: ours %u, peer %u, second element %d",
                   own_f, peer_f, ie2 ? (int) peer2_f : -1);
  HEGEL_ASSERT_LE (got_f, own_f, "stored MPDU field above ours (peer %u)", peer_f);

  if (peer_f <= 2) {
    HEGEL_ASSERT_EQ (got_f, own_f < peer_f ? own_f : peer_f,
                     "stored MPDU field: ours %u, peer %u", own_f, peer_f);
    if (!ie2 || peer2_f <= 2) {
      unsigned want = mpdu_len[own_f];

      if (mpdu_len[peer_f] < want)
        want = mpdu_len[peer_f];
      if (ie2 && mpdu_len[peer2_f] < want)
        want = mpdu_len[peer2_f];
      HEGEL_ASSERT_EQ (got_len, want,
                       "max_amsdu_len: ours %u, peer %u, second element %d "
                       "(fields: 0 = 3895, 1 = 7991, 2 = 11454)",
                       own_f, peer_f, ie2 ? (int) peer2_f : -1);
    }
  }

  HEGEL_ASSERT_EQ (vht_log.recalc_aggregates, 1, "ieee80211_sta_recalc_aggregates calls");
  HEGEL_ASSERT (vht_log.recalc_sta == &e.sta.sta,
                "ieee80211_sta_recalc_aggregates called for another station");

  free (ie2);
  free (ie);
}

int
main (void)
{
  hegel_run_test_n (prop_sta_cap_amsdu, 3000);
  return 0;
}
