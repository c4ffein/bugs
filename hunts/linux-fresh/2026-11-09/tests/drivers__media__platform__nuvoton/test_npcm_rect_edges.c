/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Edge cases of npcm_video_get_rect_list (nuvoton npcm-video.c).
**  - no changed tile: the output list is empty and rect_cnt is 0;
**  - every tile changed: the output covers the whole frame exactly;
**  - a single changed tile at a drawn position: exactly its own 16x16 area is
**    covered (clipped to the frame at the right/bottom edge), and the rect is
**    tile-aligned and non-empty.
** Frame sizes include non-multiples of 16 so the last row/column is a clipped
** (partial) tile, exercising npcm_video_new_rect's width/height clamp. */

#include "npcm_harness.h"

static void run_case (hegel_testcase *tc, unsigned int width, unsigned int height, int mode,
                      unsigned int sr, unsigned int sc)
{
  struct npcm_harness h;
  static bool covered[NPCM_MAXTILE][NPCM_MAXTILE];
  unsigned int r, c;
  struct rect_list *rl;
  char why[160], note[128];
  int cnt = 0;

  npcm_setup (&h, width, height, tc);
  memset (npcm_changed, 0, sizeof npcm_changed);
  memset (covered, 0, sizeof covered);

  if (mode == 1)
    for (r = 0; r < npcm_tile_perrow; r++)
      for (c = 0; c < npcm_tile_perline; c++)
        npcm_changed[r][c] = true;
  else if (mode == 2) {
    sr %= npcm_tile_perrow;
    sc %= npcm_tile_perline;
    npcm_changed[sr][sc] = true;
  }
  snprintf (note, sizeof note, "%ux%u mode=%d (0=none,1=all,2=single @%u,%u)",
            width, height, mode, sr, sc);
  hegel_note (tc, note);

  npcm_video_get_rect_list (&h.video, 0);

  list_for_each_entry (rl, &h.video.list[0], list) {
    HEGEL_ASSERT (npcm_mark_rect (&h, &rl->clip.c, covered, why, sizeof why),
                  "malformed rectangle: %s", why);
    cnt++;
  }
  HEGEL_ASSERT ((unsigned) cnt == h.video.rect_cnt, "rect_cnt=%u, list has %d",
                h.video.rect_cnt, cnt);

  if (mode == 0)
    HEGEL_ASSERT (cnt == 0 && h.video.rect_cnt == 0,
                  "no changes but produced %d rectangles", cnt);
  for (r = 0; r < npcm_tile_perrow; r++)
    for (c = 0; c < npcm_tile_perline; c++)
      HEGEL_ASSERT (covered[r][c] == npcm_changed[r][c],
                    "tile (row %u, col %u): changed=%d covered=%d", r, c,
                    npcm_changed[r][c], covered[r][c]);

  npcm_free_list (&h);
  HEGEL_ASSERT (npcm_live == 0, "rect_list leak: %ld still allocated", npcm_live);
}

static void test_rect_edges (hegel_testcase *tc)
{
  unsigned int width = (unsigned) hegel_draw_int (tc, 1, 512);
  unsigned int height = (unsigned) hegel_draw_int (tc, 1, 512);
  int mode = hegel_draw_int (tc, 0, 2);
  unsigned int sr = (unsigned) hegel_draw_int (tc, 0, 63);
  unsigned int sc = (unsigned) hegel_draw_int (tc, 0, 63);
  run_case (tc, width, height, mode, sr, sc);
}

int main (void)
{
  hegel_run_test_n (test_rect_edges, 2000);
  return 0;
}
