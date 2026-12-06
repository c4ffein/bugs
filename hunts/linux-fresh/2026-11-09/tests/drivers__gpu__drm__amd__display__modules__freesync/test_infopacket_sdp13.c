/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* SDP 1.3 repacking (pack_sdp_v1_3 on a DP signal, packet types FS v1..v3):
** compared with the same packet built without repacking,
**   - HB2 = 0x1D, HB3 = 0x13 << 2;
**   - PB0 = the infoframe version (old HB3 >> 2), PB1 = the infoframe length
**     (8 for v1, 9 for v2, 16 for v3);
**   - the old PB1..PB26 move up one byte, to PB2..PB27;
** and for non-DP signals, VRR or VTEM packet types, or pack_sdp_v1_3 false
** the packet is the unrepacked one.  Expected green. */
#include "infopacket_common.h"

static void test_infopacket_sdp13 (hegel_testcase *tc)
{
  fs_reset ();
  struct ip_case k;
  ip_draw (tc, &k, 600);
  k.v.send_info_frame = true;
  bool pack = hegel_draw_int (tc, 0, 3) != 0;
  struct dc_info_packet a, b;
  memset (&a, 0, sizeof a);
  memset (&b, 0, sizeof b);
  mod_freesync_build_vrr_infopacket (k.e.mod, &k.e.stream, &k.v, k.type, k.tf, &a, false);
  mod_freesync_build_vrr_infopacket (k.e.mod, &k.e.stream, &k.v, k.type, k.tf, &b, pack);
  ip_note_packet (tc, &a);
  ip_note_packet (tc, &b);
  bool repacked = pack && dc_is_dp_signal (k.e.stream.signal) && k.type != PACKET_TYPE_VRR &&
                  k.type != PACKET_TYPE_VTEM;
  if (!repacked) {
    HEGEL_ASSERT (memcmp (&a, &b, sizeof a) == 0, "packet repacked although it should not be");
    return;
  }
  int ver = ip_version (k.type);
  unsigned len = ver == 1 ? 8 : ver == 3 ? 16 : 9;
  HEGEL_ASSERT (b.hb0 == a.hb0 && b.hb1 == a.hb1 && b.hb2 == 0x1D && b.hb3 == (0x13 << 2),
                "SDP 1.3 header %02x %02x %02x %02x", b.hb0, b.hb1, b.hb2, b.hb3);
  HEGEL_ASSERT (b.sb[0] == ((a.hb3 >> 2) & 0x3F) && b.sb[1] == len, "PB0 %u PB1 %u, want %u %u",
                b.sb[0], b.sb[1], (a.hb3 >> 2) & 0x3F, len);
  for (int i = 1; i <= 26; i++)
    HEGEL_ASSERT (b.sb[i + 1] == a.sb[i], "old PB%d (0x%02x) not at PB%d (0x%02x)", i, a.sb[i],
                  i + 1, b.sb[i + 1]);
  HEGEL_ASSERT (b.valid, "repacked packet not valid");
}

int main (void)
{
  hegel_run_test_n (test_infopacket_sdp13, 1000);
  return 0;
}
