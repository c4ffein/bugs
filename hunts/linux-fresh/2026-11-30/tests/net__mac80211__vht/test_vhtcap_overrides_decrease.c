/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_apply_vhtcap_overrides(),
**            __check_vhtcap_disable()
** Property:  user overrides can only LOWER our advertised VHT capabilities,
**            only where the user's mask selects, and they do lower them:
**            no flag is gained; a flag changes only if masked; a masked flag
**            requested as 0 is cleared; the A-MPDU length exponent never
**            grows and, fully masked, becomes min (ours, requested); each
**            per-stream MCS subfield never supports more than before, is
**            untouched when unmasked and, fully masked, becomes the lesser
**            of ours and the requested one; rx_highest / tx_highest and
**            vht_supported are untouched; applying twice equals applying
**            once; nothing at all happens on a non-station interface or
**            when VHT is not supported
** Contract:  vht.c:57 "Allow user to decrease AMPDU length exponent",
**            vht.c:76 "Allow the user to decrease MCSes"; uapi nl80211.h
**            NL80211_ATTR_VHT_CAPABILITY_MASK ("which bits ... attention
**            should be paid"); callers mlme.c:603, :1904, :6580 and
**            tdls.c:519 apply it to a copy of sband->vht_cap before building
**            the element we transmit
** Inputs:    our caps: any cap word, any MCS maps; overrides: any value,
**            mask limited to mac80211_vht_capa_mod_mask (main.c:780) as
**            cfg80211 guarantees (net/wireless/mlme.c:534); interface type
**            station (mostly) or AP / IBSS / mesh
** Would catch: an override that raises an MCS or the exponent (comparison
**            the wrong way round, NOT_SUPPORTED treated as the largest
**            value); a wrong shift touching a neighbouring stream; a flag
**            cleared without its mask bit; a non-idempotent rewrite
** Artifact risk: the mod mask is restated in common.h from main.c:780; if
**            it is wrong the generator is narrower or wider than the kernel,
**            but no assertion depends on bits outside it */

#include "hegel_c.h"
#include "common.h"

static void
check_map (const char *which, u16 before, u16 after, u16 mask, u16 capa)
{
  int i;

  for (i = 0; i < 8; i++) {
    unsigned c = mcs_field (before, i), r = mcs_field (after, i);
    unsigned m = mcs_field (mask, i), n = mcs_field (capa, i);

    HEGEL_ASSERT_LE (mcs_level (r), mcs_level (c),
                     "%s stream %d raised: subfield %u -> %u (mask %u, requested %u)",
                     which, i + 1, c, r, m, n);
    if (m == 0)
      HEGEL_ASSERT_EQ (r, c, "%s stream %d changed without a mask", which, i + 1);
    if (m == 3) {
      unsigned want = mcs_level (c) < mcs_level (n) ? mcs_level (c) : mcs_level (n);

      HEGEL_ASSERT_EQ (mcs_level (r), want,
                       "%s stream %d fully masked: ours %u, requested %u, got %u",
                       which, i + 1, c, n, r);
    }
  }
}

static void
prop_overrides_decrease (hegel_testcase *tc)
{
  const u32 exp_mask = IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_MASK;
  const u32 flags = VHT_CAPA_MOD_MASK_INFO
                    & ~(IEEE80211_VHT_CAP_RXSTBC_MASK | exp_mask);
  struct vht_env               e;
  struct ieee80211_sta_vht_cap before, after, again;
  enum nl80211_iftype type = hegel_draw_bool (tc) ? NL80211_IFTYPE_STATION
                                                  : gen_iftype (tc);
  bool supported = hegel_draw_int (tc, 0, 7) != 0;
  u32  mask_info = gen_u32 (tc) & VHT_CAPA_MOD_MASK_INFO;
  u32  capa_info = gen_u32 (tc);
  u16  mask_rx = gen_mcs_map (tc, false), mask_tx = gen_mcs_map (tc, false);
  u16  capa_rx = gen_mcs_map (tc, false), capa_tx = gen_mcs_map (tc, false);
  unsigned e_before, e_after, e_req;

  vht_env_init (&e, type);
  e.sdata.u.mgd.vht_capa_mask.vht_cap_info = cpu_to_le32 (mask_info);
  e.sdata.u.mgd.vht_capa_mask.supp_mcs.rx_mcs_map = cpu_to_le16 (mask_rx);
  e.sdata.u.mgd.vht_capa_mask.supp_mcs.tx_mcs_map = cpu_to_le16 (mask_tx);
  e.sdata.u.mgd.vht_capa.vht_cap_info = cpu_to_le32 (capa_info);
  e.sdata.u.mgd.vht_capa.supp_mcs.rx_mcs_map = cpu_to_le16 (capa_rx);
  e.sdata.u.mgd.vht_capa.supp_mcs.tx_mcs_map = cpu_to_le16 (capa_tx);

  gen_own_cap (tc, &before, false);
  before.vht_supported = supported;
  memcpy (&after, &before, sizeof (after));

  ieee80211_apply_vhtcap_overrides (&e.sdata, &after);

  if (!supported || type != NL80211_IFTYPE_STATION) {
    HEGEL_ASSERT_BYTES_EQ (&after, &before, sizeof (after),
                           "caps changed with vht_supported=%d on iftype %d",
                           (int) supported, (int) type);
    return;
  }

  /* what overrides never touch */
  HEGEL_ASSERT_EQ (after.vht_supported, before.vht_supported);
  HEGEL_ASSERT_EQ (after.vht_mcs.rx_highest, before.vht_mcs.rx_highest);
  HEGEL_ASSERT_EQ (after.vht_mcs.tx_highest, before.vht_mcs.tx_highest);

  /* cap word, outside the A-MPDU exponent (a number, checked below) */
  HEGEL_ASSERT_EQ ((after.cap & ~exp_mask) & ~before.cap, 0u,
                   "capability bits gained: before 0x%08x after 0x%08x",
                   before.cap, after.cap);
  HEGEL_ASSERT_EQ (((after.cap ^ before.cap) & ~exp_mask) & ~mask_info, 0u,
                   "unmasked bits changed: before 0x%08x after 0x%08x mask 0x%08x",
                   before.cap, after.cap, mask_info);
  HEGEL_ASSERT_EQ (after.cap & flags & mask_info & ~capa_info, 0u,
                   "masked flag requested off is still on: after 0x%08x mask 0x%08x req 0x%08x",
                   after.cap, mask_info, capa_info);
  HEGEL_ASSERT_EQ ((after.cap ^ before.cap) & flags & capa_info, 0u,
                   "flag requested on was changed: before 0x%08x after 0x%08x",
                   before.cap, after.cap);

  /* A-MPDU length exponent */
  e_before = ampdu_exp (before.cap);
  e_after = ampdu_exp (after.cap);
  e_req = ampdu_exp (capa_info);
  HEGEL_ASSERT_LE (e_after, e_before, "A-MPDU exponent raised (requested %u)", e_req);
  HEGEL_ASSERT (e_after == e_before || e_after == e_req,
                "A-MPDU exponent %u is neither ours (%u) nor the requested one (%u)",
                e_after, e_before, e_req);
  if ((mask_info & exp_mask) == 0)
    HEGEL_ASSERT_EQ (e_after, e_before, "A-MPDU exponent changed without a mask");
  if ((mask_info & exp_mask) == exp_mask)
    HEGEL_ASSERT_EQ (e_after, e_before < e_req ? e_before : e_req,
                     "A-MPDU exponent fully masked: ours %u, requested %u",
                     e_before, e_req);

  /* MCS maps, stream by stream */
  check_map ("rx", le16_to_cpu (before.vht_mcs.rx_mcs_map),
             le16_to_cpu (after.vht_mcs.rx_mcs_map), mask_rx, capa_rx);
  check_map ("tx", le16_to_cpu (before.vht_mcs.tx_mcs_map),
             le16_to_cpu (after.vht_mcs.tx_mcs_map), mask_tx, capa_tx);

  /* applying the same overrides again changes nothing */
  memcpy (&again, &after, sizeof (again));
  ieee80211_apply_vhtcap_overrides (&e.sdata, &again);
  HEGEL_ASSERT_BYTES_EQ (&again, &after, sizeof (again), "not idempotent");
}

int
main (void)
{
  hegel_run_test_n (prop_overrides_decrease, 3000);
  return 0;
}
