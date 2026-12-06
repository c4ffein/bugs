/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* __lpc_set_mac / __lpc_get_mac (nxp lpc_eth.c): the station-address helpers
** pack a 6-byte MAC into three 16-bit station-address registers and read it
** back.  Properties for a random MAC:
**  - round-trip: __lpc_get_mac(__lpc_set_mac(mac)) == mac;
**  - hardware layout (differential against the chip's documented register map,
**    so a set/get pair that is self-consistent but wrong is still caught):
**    SA2 = b0 | b1<<8, SA1 = b2 | b3<<8, SA0 = b4 | b5<<8, and the upper 16
**    bits of each register are left zero. */

#include "lpc_harness.h"

static void test_mac (hegel_testcase *tc)
{
  struct lpc_harness h;
  u8 mac[ETH_ALEN], out[ETH_ALEN];
  int i;
  char note[64];

  lpc_setup (&h);
  for (i = 0; i < ETH_ALEN; i++)
    mac[i] = (u8) hegel_draw_int (tc, 0, 255);
  snprintf (note, sizeof note, "MAC %02x:%02x:%02x:%02x:%02x:%02x",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  hegel_note (tc, note);

  __lpc_set_mac (&h.pldat, mac);
  __lpc_get_mac (&h.pldat, out);

  HEGEL_ASSERT (memcmp (mac, out, ETH_ALEN) == 0,
                "round-trip mismatch: got %02x:%02x:%02x:%02x:%02x:%02x",
                out[0], out[1], out[2], out[3], out[4], out[5]);

  HEGEL_ASSERT (lpc_reg (&h, LPC_SA2) == ((u32) mac[0] | (u32) mac[1] << 8),
                "SA2 = 0x%08x, expected b0|b1<<8", lpc_reg (&h, LPC_SA2));
  HEGEL_ASSERT (lpc_reg (&h, LPC_SA1) == ((u32) mac[2] | (u32) mac[3] << 8),
                "SA1 = 0x%08x, expected b2|b3<<8", lpc_reg (&h, LPC_SA1));
  HEGEL_ASSERT (lpc_reg (&h, LPC_SA0) == ((u32) mac[4] | (u32) mac[5] << 8),
                "SA0 = 0x%08x, expected b4|b5<<8", lpc_reg (&h, LPC_SA0));
}

int main (void)
{
  hegel_run_test_n (test_mac, 2000);
  return 0;
}
