/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_vht_cap_ie_to_sta_vht_cap()
**            with user capability overrides configured
** Property:  the user's VHT overrides restrict what we store for a station
**            exactly when that station is the AP of a station interface
**            (not a TDLS peer, not a station of an AP / IBSS / mesh
**            interface).  Metamorphic, with the function as its own oracle:
**              on a station interface, non-TDLS peer:
**                result (overrides configured, our caps C)
**                  == result (no overrides, our caps = overrides applied to C)
**              in every other case:
**                result (overrides configured, C) == result (no overrides, C)
**            and our caps C (callers pass the band's, const) are unchanged
** Contract:  vht.c:167-175 "If user has specified capability overrides,
**            take care of that if the station we're setting up is the AP
**            that we advertised a restricted capability set to.  Override
**            our own capabilities and then use those below."
** Inputs:    overrides: any value, mask within mac80211_vht_capa_mod_mask
**            (main.c:780), any MCS masks; interface type station (half the
**            cases) or AP / IBSS / mesh; TDLS peer flag either way; peer
**            element any 12 bytes; our caps any
** Would catch: overrides leaking into TDLS links or AP-side stations (we
**            advertised full caps there); overrides ignored for the AP;
**            overrides written into the shared band caps instead of a copy
** Artifact risk: both sides of each comparison run the same kernel code,
**            so this cannot see a bug common to both paths (the model
**            tests cover the paths themselves) */

#include "hegel_c.h"
#include "common.h"

static void
run_once (enum nl80211_iftype type, bool tdls,
          const struct ieee80211_vht_cap *capa,
          const struct ieee80211_vht_cap *capa_mask,
          const struct ieee80211_sta_vht_cap *own,
          const struct ieee80211_vht_cap *ie,
          struct ieee80211_sta_vht_cap *out, u16 *amsdu)
{
  struct vht_env e;

  vht_env_init (&e, type);
  if (tdls)
    e.sta._flags |= 1UL << WLAN_STA_TDLS_PEER;
  e.pub.ht_cap.ht_supported = true;
  e.pub.agg.max_amsdu_len = 1;
  if (capa) {
    e.sdata.u.mgd.vht_capa = *capa;
    e.sdata.u.mgd.vht_capa_mask = *capa_mask;
  }

  ieee80211_vht_cap_ie_to_sta_vht_cap (&e.sdata, vht_env_band (&e), own, ie, NULL,
                                       &e.link_sta);

  /* field by field: struct padding is not part of the result */
  memset (out, 0, sizeof (*out));
  out->vht_supported = e.pub.vht_cap.vht_supported;
  out->cap = e.pub.vht_cap.cap;
  out->vht_mcs = e.pub.vht_cap.vht_mcs;
  *amsdu = e.pub.agg.max_amsdu_len;
}

static void
prop_override_scope (hegel_testcase *tc)
{
  struct ieee80211_vht_cap     capa, capa_mask;
  struct ieee80211_sta_vht_cap own, own_before, own_overridden, with, without;
  struct ieee80211_vht_cap *   ie;
  enum nl80211_iftype type = hegel_draw_bool (tc) ? NL80211_IFTYPE_STATION
                                                  : gen_iftype (tc);
  bool tdls = hegel_draw_bool (tc);
  bool applies = type == NL80211_IFTYPE_STATION && !tdls;
  u16  amsdu_with, amsdu_without;

  memset (&capa, 0, sizeof (capa));
  memset (&capa_mask, 0, sizeof (capa_mask));
  capa.vht_cap_info = cpu_to_le32 (gen_u32 (tc));
  capa.supp_mcs.rx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, false));
  capa.supp_mcs.tx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, false));
  capa_mask.vht_cap_info = cpu_to_le32 (gen_u32 (tc) & VHT_CAPA_MOD_MASK_INFO);
  capa_mask.supp_mcs.rx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, false));
  capa_mask.supp_mcs.tx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, false));

  gen_own_cap (tc, &own, false);
  memcpy (&own_before, &own, sizeof (own));
  ie = gen_peer_ie (tc, false);

  /* what the kernel does: overrides configured on the interface */
  run_once (type, tdls, &capa, &capa_mask, &own, ie, &with, &amsdu_with);
  HEGEL_ASSERT_BYTES_EQ (&own, &own_before, sizeof (own), "our own caps were modified");

  /* the reference: no overrides configured; where they must apply, our caps
  ** are overridden first, on a station interface as mlme.c:603 does */
  memcpy (&own_overridden, &own, sizeof (own));
  if (applies) {
    struct vht_env e;

    vht_env_init (&e, NL80211_IFTYPE_STATION);
    e.sdata.u.mgd.vht_capa = capa;
    e.sdata.u.mgd.vht_capa_mask = capa_mask;
    ieee80211_apply_vhtcap_overrides (&e.sdata, &own_overridden);
  }
  run_once (type, tdls, NULL, NULL, &own_overridden, ie, &without, &amsdu_without);

  HEGEL_ASSERT_EQ (with.vht_supported, without.vht_supported,
                   "vht_supported (iftype %d, TDLS %d, overrides must %s)",
                   (int) type, (int) tdls, applies ? "apply" : "not apply");
  HEGEL_ASSERT_EQ (with.cap, without.cap,
                   "cap (iftype %d, TDLS %d, overrides must %s)",
                   (int) type, (int) tdls, applies ? "apply" : "not apply");
  HEGEL_ASSERT_BYTES_EQ (&with.vht_mcs, &without.vht_mcs, sizeof (with.vht_mcs),
                         "MCS info (iftype %d, TDLS %d, overrides must %s)",
                         (int) type, (int) tdls, applies ? "apply" : "not apply");
  HEGEL_ASSERT_EQ (amsdu_with, amsdu_without, "max_amsdu_len");

  free (ie);
}

int
main (void)
{
  hegel_run_test_n (prop_override_scope, 3000);
  return 0;
}
