/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* _rtl92ee_get_chnl_group(): which of the PROM's tx-power groups a channel
** reads its base power from (6 groups at 2.4 GHz, of which the 5 the
** function returns plus channel 14's own; 14 groups at 5 GHz).
**
** Properties, for a drawn channel / 80 MHz block:
**   - range: any u8 gives a group < MAX_CHNL_GROUP_5G, and a 2.4 GHz
**     channel (1..14) a group < MAX_CHNL_GROUP_24G - 1 (group 5 is channel
**     14's CCK slot, read separately by the caller);
**   - 2.4 GHz model: 1-2 -> 0, 3-5 -> 1, 6-8 -> 2, 9-11 -> 3, 12-14 -> 4;
**   - 5 GHz plan (channel5g[], the order the caller walks): groups are
**     non-decreasing along the plan, and every one of the 14 groups is
**     used by some channel (otherwise a PROM byte is dead and another
**     channel reads a neighbour's power);
**   - 80 MHz blocks (channel5g_80m[] centres c): the caller averages
**     base[g] and base[g + 1] with g = group(c), so g + 1 must stay below
**     14 and the block's four 20 MHz channels (c-6, c-2, c+2, c+6) must
**     read exactly groups g and g + 1. */
#include "extra_hw.h"

static int model_group_24g(int ch)
{
  if (ch <= 2)
    return 0;
  return (ch - 3) / 3 + 1;
}

static void test_chnl_group(hegel_testcase *tc)
{
  int ch = hegel_draw_int(tc, 0, 255);
  int b = hegel_draw_int(tc, 0, CHANNEL_MAX_NUMBER_5G_80M - 1);
  u8 g = _rtl92ee_get_chnl_group((u8)ch);
  int used[MAX_CHNL_GROUP_5G] = { 0 };
  int i, prev = -1;
  u8 c, g80;
  int offs[4] = { -6, -2, 2, 6 };

  hw_channels_init();

  HEGEL_ASSERT(g < MAX_CHNL_GROUP_5G, "channel %d -> group %u, out of range", ch, g);
  if (ch >= 1 && ch <= 14) {
    HEGEL_ASSERT(g < MAX_CHNL_GROUP_24G - 1, "2.4 GHz channel %d -> group %u", ch, g);
    HEGEL_ASSERT(g == model_group_24g(ch), "2.4 GHz channel %d -> group %u, expected %d",
                 ch, g, model_group_24g(ch));
  }

  for (i = 0; i < CHANNEL_MAX_NUMBER_5G; i++) {
    int gi = _rtl92ee_get_chnl_group(channel5g[i]);

    HEGEL_ASSERT(gi < MAX_CHNL_GROUP_5G, "5 GHz channel %u -> group %d", channel5g[i], gi);
    HEGEL_ASSERT(gi >= prev, "5 GHz groups decrease: channel %u -> %d after %d",
                 channel5g[i], gi, prev);
    prev = gi;
    used[gi] = 1;
  }
  for (i = 0; i < MAX_CHNL_GROUP_5G; i++)
    HEGEL_ASSERT(used[i], "5 GHz power group %d is read by no channel", i);

  c = channel5g_80m[b];
  g80 = _rtl92ee_get_chnl_group(c);
  HEGEL_ASSERT(g80 + 1 < MAX_CHNL_GROUP_5G, "80 MHz centre %u -> group %u, g+1 out of range",
               c, g80);
  for (i = 0; i < 4; i++) {
    u8 sub = (u8)(c + offs[i]);
    u8 gs = _rtl92ee_get_chnl_group(sub);
    u8 want = (u8)(g80 + (offs[i] > 0 ? 1 : 0));

    HEGEL_ASSERT(gs == want, "80 MHz block %u: 20 MHz channel %u -> group %u, expected %u",
                 c, sub, gs, want);
  }
}

int main(void)
{
  hegel_run_test_n(test_chnl_group, 500);
  return 0;
}
