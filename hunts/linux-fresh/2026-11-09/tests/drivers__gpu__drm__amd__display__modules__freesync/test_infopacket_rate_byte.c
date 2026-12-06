/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* v1/v2 FreeSync infopackets for panels above 255 Hz: PB7/PB8 are one byte
** of refresh rate in Hz (only v3 adds the bits 11:8 in PB11/PB12).  Property:
** a rate that does not fit is saturated at 255 (a sink must never be told a
** LOWER maximum than the panel's: 360 Hz must not read as 104 Hz).  The
** builder stores (unsigned char) of the rate, i.e. its low byte: expected
** red? -- whether a v1/v2 sink can come with a >255 Hz mode is the question
** for the maintainers; v3 test_infopacket covers the 12-bit path. */
#include "infopacket_common.h"

static void test_infopacket_rate_byte (hegel_testcase *tc)
{
  fs_reset ();
  struct ip_case k;
  ip_draw (tc, &k, 600);
  k.v.send_info_frame = true;
  k.type = HEGEL_DRAW_BOOL () ? PACKET_TYPE_FS_V1 : PACKET_TYPE_FS_V2;
  hegel_assume (tc, ip_hz (k.v.max_refresh_in_uhz) > 255);
  struct dc_info_packet p;
  memset (&p, 0, sizeof p);
  mod_freesync_build_vrr_infopacket (k.e.mod, &k.e.stream, &k.v, k.type, k.tf, &p, false);
  ip_note_packet (tc, &p);
  ip_check_common (tc, &k, &p);
  unsigned mx = ip_hz (k.v.max_refresh_in_uhz);
  HEGEL_ASSERT (p.sb[8] == 255, "max rate %u Hz encoded as PB8 = %u", mx, p.sb[8]);
}

int main (void)
{
  hegel_run_test_n (test_infopacket_rate_byte, 500);
  return 0;
}
