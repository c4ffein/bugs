/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* mod_freesync_build_vrr_infopacket (no SDP 1.3 repacking), every packet
** type, signal, VRR state, transfer function, refresh rates up to 255 Hz:
**   - send_info_frame false: the packet is left untouched (zero);
**   - otherwise the header for the signal and version, a checksum making
**     header + payload sum to 0 mod 256, the OUI, PB6/PB9 flag bits, zero
**     reserved bytes (infopacket_common.h), and the rate fields: v1/v2 PB7 =
**     min (active states) or max rate, PB8 = max rate, in Hz rounded; v3
**     12-bit rates with PB7 = fixed / min / min / max rate for ACTIVE_FIXED /
**     ACTIVE_VARIABLE / INACTIVE / other states, PB16 = fixed bit.
** Expected green. */
#include "infopacket_common.h"

static void test_infopacket (hegel_testcase *tc)
{
  fs_reset ();
  struct ip_case k;
  ip_draw (tc, &k, 255);
  struct dc_info_packet p;
  memset (&p, 0, sizeof p);
  mod_freesync_build_vrr_infopacket (k.e.mod, &k.e.stream, &k.v, k.type, k.tf, &p, false);
  ip_note_packet (tc, &p);
  if (!k.v.send_info_frame) {
    struct dc_info_packet z;
    memset (&z, 0, sizeof z);
    HEGEL_ASSERT (memcmp (&p, &z, sizeof p) == 0, "packet written although send_info_frame is false");
    return;
  }
  ip_check_common (tc, &k, &p);
  unsigned mn = ip_hz (k.v.min_refresh_in_uhz), mx = ip_hz (k.v.max_refresh_in_uhz);
  unsigned fx = ip_hz (k.v.fixed_refresh_in_uhz);
  enum mod_vrr_state st = k.v.state;
  if (ip_version (k.type) < 3) {
    unsigned pb7 = ip_active (st) ? mn : mx;
    HEGEL_ASSERT (p.sb[7] == pb7 && p.sb[8] == mx, "v1/2 rates PB7 %u PB8 %u, want %u %u", p.sb[7],
                  p.sb[8], pb7, mx);
  } else {
    unsigned prog = st == VRR_STATE_ACTIVE_FIXED ? fx
                  : (st == VRR_STATE_ACTIVE_VARIABLE || st == VRR_STATE_INACTIVE) ? mn : mx;
    unsigned got_min = ((unsigned) (p.sb[11] & 0x0F) << 8) | p.sb[7];
    unsigned got_max = ((unsigned) (p.sb[12] & 0x0F) << 8) | p.sb[8];
    HEGEL_ASSERT (got_min == prog && got_max == mx, "v3 rates %u/%u, want %u/%u", got_min, got_max,
                  prog, mx);
    HEGEL_ASSERT (p.sb[16] == (st == VRR_STATE_ACTIVE_FIXED), "PB16 %u", p.sb[16]);
  }
}

int main (void)
{
  hegel_run_test_n (test_infopacket, 2000);
  return 0;
}
