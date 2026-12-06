/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared drawing and checks for the test_infopacket* tests
** (mod_freesync_build_vrr_infopacket).  The expected layout is the one its
** comments document: AMD OUI 00001A in PB1..PB3, PB6 flag bits, PB7/PB8
** refresh rates in Hz (v3: 12 bits with the MSBs in PB11/PB12), PB9 EOTF
** bits, PB16 fixed-rate bit, HB0..HB3 per signal and version, PB0 the
** one-byte complement checksum of header + payload. */
#ifndef INFOPACKET_COMMON_H
#define INFOPACKET_COMMON_H
#include "fs_harness.h"

struct ip_case {
  struct fs_env e;
  struct mod_vrr_params v;
  enum vrr_packet_type type;
  enum color_transfer_func tf;
};

static void ip_draw (hegel_testcase *tc, struct ip_case *k, unsigned max_hz)
{
  fs_env_init (tc, &k->e, NULL);
  memset (&k->v, 0, sizeof k->v);
  k->v.state = (enum mod_vrr_state) hegel_draw_int (tc, 0, 4);
  k->v.send_info_frame = hegel_draw_int (tc, 0, 7) != 0;
  k->v.max_refresh_in_uhz = (uint32_t) hegel_draw_u64 (tc, 0, (uint64_t) max_hz * 1000000);
  k->v.min_refresh_in_uhz = (uint32_t) hegel_draw_u64 (tc, 0, k->v.max_refresh_in_uhz);
  k->v.fixed_refresh_in_uhz = (uint32_t) hegel_draw_u64 (tc, k->v.min_refresh_in_uhz,
                                                         k->v.max_refresh_in_uhz);
  k->type = (enum vrr_packet_type) hegel_draw_int (tc, 0, 4);
  k->tf = (enum color_transfer_func) hegel_draw_int (tc, 0, 8);
  char msg[160];
  snprintf (msg, sizeof msg, "type %d tf %d signal 0x%x desktop %d state %d send %d min %u max %u fixed %u",
            k->type, k->tf, k->e.stream.signal, k->e.stream.freesync_on_desktop, k->v.state,
            k->v.send_info_frame, k->v.min_refresh_in_uhz, k->v.max_refresh_in_uhz,
            k->v.fixed_refresh_in_uhz);
  hegel_note (tc, msg);
}

static unsigned ip_hz (uint32_t uhz) { return (uhz + 500000) / 1000000; }
static int ip_version (enum vrr_packet_type t)
{
  return t == PACKET_TYPE_FS_V3 ? 3 : t == PACKET_TYPE_FS_V2 ? 2 : 1;
}
static bool ip_active (enum mod_vrr_state s)
{
  return s == VRR_STATE_ACTIVE_VARIABLE || s == VRR_STATE_ACTIVE_FIXED;
}

static void ip_note_packet (hegel_testcase *tc, const struct dc_info_packet *p)
{
  char msg[200];
  int n = snprintf (msg, sizeof msg, "packet valid %d hb %02x %02x %02x %02x sb", p->valid, p->hb0,
                    p->hb1, p->hb2, p->hb3);
  for (int i = 0; i < 32 && n < (int) sizeof msg - 4; i++)
    n += snprintf (msg + n, sizeof msg - (size_t) n, " %02x", p->sb[i]);
  hegel_note (tc, msg);
}

/* Header, checksum, OUI, flags, EOTF, reserved bytes: everything but the
** PB7/PB8 (+PB11/PB12) rate fields. */
static void ip_check_common (hegel_testcase *tc, const struct ip_case *k,
                             const struct dc_info_packet *p)
{
  int ver = ip_version (k->type);
  enum mod_vrr_state st = k->v.state;
  enum signal_type sig = k->e.stream.signal;
  unsigned payload = 0;
  HEGEL_ASSERT (p->valid, "packet not valid");
  if (dc_is_hdmi_signal (sig)) {
    unsigned len = ver == 1 ? 8 : ver == 2 ? 9 : 16;
    HEGEL_ASSERT (p->hb0 == 0x83 && p->hb1 == ver && p->hb2 == len && p->hb3 == 0,
                  "HDMI v%d header %02x %02x %02x %02x", ver, p->hb0, p->hb1, p->hb2, p->hb3);
    payload = len;
  } else if (dc_is_dp_signal (sig)) {
    HEGEL_ASSERT (p->hb0 == 0 && p->hb1 == 0x83 && p->hb2 == 0x1B && p->hb3 == (ver << 2),
                  "DP v%d header %02x %02x %02x %02x", ver, p->hb0, p->hb1, p->hb2, p->hb3);
    payload = 0x1B;
  } else {
    HEGEL_ASSERT (p->hb0 == 0 && p->hb1 == 0 && p->hb2 == 0 && p->hb3 == 0, "header on signal 0x%x",
                  sig);
  }
  if (payload) {
    unsigned sum = p->hb0 + p->hb1 + p->hb2 + p->hb3;
    for (unsigned i = 0; i <= payload; i++) sum += p->sb[i];
    HEGEL_ASSERT (sum % 256 == 0, "checksum: header + PB0..PB%u sum to 0x%x mod 256", payload,
                  sum % 256);
  }
  HEGEL_ASSERT (p->sb[1] == 0x1A && p->sb[2] == 0 && p->sb[3] == 0, "OUI %02x %02x %02x", p->sb[1],
                p->sb[2], p->sb[3]);
  unsigned f = 0;
  if (st != VRR_STATE_UNSUPPORTED) f |= 1;
  if (st != VRR_STATE_DISABLED && st != VRR_STATE_UNSUPPORTED) f |= 2;
  if (k->e.stream.freesync_on_desktop ? (f & 2) : ip_active (st)) f |= 4;
  unsigned pb9 = 0;
  if (ver >= 2 && k->tf != TRANSFER_FUNC_UNKNOWN) {
    if (k->tf == TRANSFER_FUNC_PQ2084) pb9 |= 0x20;
    else {
      f |= 8;
      if (k->tf == TRANSFER_FUNC_GAMMA_22) pb9 |= 0x04;
    }
  }
  HEGEL_ASSERT (p->sb[6] == f, "PB6 0x%02x, want 0x%02x", p->sb[6], f);
  HEGEL_ASSERT (p->sb[9] == pb9, "PB9 0x%02x, want 0x%02x", p->sb[9], pb9);
  static const int reserved[] = { 4, 5, 10, 13, 14, 15, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,
                                  27, 28, 29, 30, 31 };
  for (unsigned i = 0; i < sizeof reserved / sizeof reserved[0]; i++)
    HEGEL_ASSERT (p->sb[reserved[i]] == 0, "reserved PB%d = 0x%02x", reserved[i],
                  p->sb[reserved[i]]);
  if (ver < 3)
    HEGEL_ASSERT (p->sb[11] == 0 && p->sb[12] == 0 && p->sb[16] == 0, "v%d sets v3-only bytes", ver);
}

#endif
