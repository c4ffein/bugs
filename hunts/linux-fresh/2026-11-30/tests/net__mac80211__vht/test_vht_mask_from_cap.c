/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_get_vht_mask_from_cap()
** Property:  for every MCS map, vht_mask[nss] has bit m set exactly when the
**            map's subfield for that stream count supports MCS m: subfield
**            0 -> MCS 0..7, 1 -> 0..8, 2 -> 0..9, 3 -> none; all eight
**            entries are written and nothing beyond them
** Contract:  include/linux/ieee80211-vht.h enum ieee80211_vht_mcs_support
**            ("MCSes 0-7 are supported for the number of streams", ...);
**            callers rate.c:816 (AND with the user's rate mask, per stream)
**            and iface.c:2395 (default rate mask from the band's rx_mcs_map)
** Inputs:    cap: any 16 bits, drawn as eight 2-bit subfields; the output
**            array is a heap block of exactly NL80211_VHT_NSS_MAX u16
** Would catch: 0x01FF / 0x03FF swapped; a subfield read at the wrong shift;
**            fewer than eight entries written (stale stack in rate.c:813);
**            a ninth entry written (ASan)
** Artifact risk: none known (pure function, real ieee80211-vht.h constants) */

#include "hegel_c.h"
#include "common.h"

static void
prop_mask_from_cap (hegel_testcase *tc)
{
  u16  cap = gen_mcs_map (tc, false);
  u16 *mask = malloc (NL80211_VHT_NSS_MAX * sizeof (u16));
  int  nss, m;

  if (!mask)
    hegel_health_fail ("malloc failed");
  for (nss = 0; nss < NL80211_VHT_NSS_MAX; nss++)
    mask[nss] = 0xA5A5;                 /* not a value the function produces */

  ieee80211_get_vht_mask_from_cap (cpu_to_le16 (cap), mask);

  for (nss = 0; nss < NL80211_VHT_NSS_MAX; nss++) {
    unsigned field = mcs_field (cap, nss);

    for (m = 0; m < 16; m++) {
      /* subfield f < 3 supports MCS 0 .. 7 + f; subfield 3 supports none */
      int want = field != 3 && m <= 7 + (int) field;
      int got = (mask[nss] >> m) & 1;

      HEGEL_ASSERT_EQ (got, want,
                       "cap 0x%04x, %d streams (subfield %u), MCS %d: mask 0x%04x",
                       cap, nss + 1, field, m, mask[nss]);
    }
  }
  free (mask);
}

int
main (void)
{
  hegel_run_test_n (prop_mask_from_cap, 2000);
  return 0;
}
