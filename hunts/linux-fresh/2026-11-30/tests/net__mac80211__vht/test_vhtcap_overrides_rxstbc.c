/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_apply_vhtcap_overrides()
** Property:  the Rx STBC field is one of the capabilities mac80211 tells
**            userspace it can override, so when the user masks the whole
**            field and asks for fewer Rx STBC streams than the driver has,
**            the capabilities we advertise carry no more than the requested
**            number (and never more than the driver's)
** Contract:  net/mac80211/main.c:780 mac80211_vht_capa_mod_mask lists
**            IEEE80211_VHT_CAP_RXSTBC_MASK; include/net/cfg80211.h:6517
**            "@vht_capa_mod_mask: Specify what VHT capabilities can be
**            over-ridden"; the HT twin honours its Rx STBC override
**            (ht.c:112 "Allow user to configure RX STBC bits")
** Inputs:    station interface, VHT supported; our Rx STBC 0..4 streams
**            (the defined values), requested 0..4; mask = the whole Rx STBC
**            field plus any other overridable bits; everything else any
** Would catch: an override bit that is advertised as supported but that
**            apply_vhtcap_overrides() never looks at
** Artifact risk: uapi nl80211.h calls overrides "suggestions [that] may be
**            ignored by the driver", so a maintainer may answer by dropping
**            the bit from the mod mask instead of honouring it; either way
**            the advertised mask and the code disagree.  Expected red. */

#include "hegel_c.h"
#include "common.h"

static void
prop_rxstbc_override (hegel_testcase *tc)
{
  const u32 stbc_mask = IEEE80211_VHT_CAP_RXSTBC_MASK;
  struct vht_env               e;
  struct ieee80211_sta_vht_cap own;
  unsigned ours = (unsigned) hegel_draw_int (tc, 0, 4);
  unsigned req = (unsigned) hegel_draw_int (tc, 0, 4);
  u32      mask_info = (gen_u32 (tc) & VHT_CAPA_MOD_MASK_INFO) | stbc_mask;
  u32      capa_info = (gen_u32 (tc) & ~stbc_mask)
                       | (req << IEEE80211_VHT_CAP_RXSTBC_SHIFT);
  unsigned got;

  vht_env_init (&e, NL80211_IFTYPE_STATION);
  e.sdata.u.mgd.vht_capa_mask.vht_cap_info = cpu_to_le32 (mask_info);
  e.sdata.u.mgd.vht_capa.vht_cap_info = cpu_to_le32 (capa_info);

  gen_own_cap (tc, &own, true);
  own.cap = (own.cap & ~stbc_mask) | (ours << IEEE80211_VHT_CAP_RXSTBC_SHIFT);

  ieee80211_apply_vhtcap_overrides (&e.sdata, &own);

  got = (own.cap & stbc_mask) >> IEEE80211_VHT_CAP_RXSTBC_SHIFT;
  HEGEL_ASSERT_LE (got, ours, "Rx STBC raised above the driver's");
  HEGEL_ASSERT_LE (got, req,
                   "Rx STBC override ignored: driver %u streams, user asked for %u "
                   "with the whole field masked, still advertising %u",
                   ours, req, got);
}

int
main (void)
{
  hegel_run_test_n (prop_rxstbc_override, 1000);
  return 0;
}
