/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* npcm_video_get_rect_list and the rect-table helpers (nuvoton npcm-video.c):
** the VCD diff table marks which 16x16 tiles of a captured frame changed; the
** encoder builds a list of rectangles covering the changed region (merging
** horizontally/vertically adjacent tiles).  Model property on a random frame
** size and a random changed-tile set:
**   the pixel area covered by the produced rectangles equals exactly the
**   changed tiles' area.
** A tile dropped (a changed region left unencoded -> visible corruption) or an
** unchanged tile covered is caught by the set-equality check.  Also checked
** per rectangle: tile-aligned origin, inside the frame, non-empty; rect_cnt
** equals the number of list entries; and every rect_list is accounted for
** (merges kfree the ones they fold, the rest are freed here -> no leak). */

#include "npcm_harness.h"

static void test_rect_cover (hegel_testcase *tc)
{
  struct npcm_harness h;
  unsigned int width = (unsigned) hegel_draw_int (tc, 16, 512);
  unsigned int height = (unsigned) hegel_draw_int (tc, 16, 512);
  unsigned int r, c, nchanged = 0, listed;
  static bool covered[NPCM_MAXTILE][NPCM_MAXTILE];
  struct rect_list *rl;
  struct list_head *head;
  char note[96], why[160];
  int cnt;

  npcm_setup (&h, width, height, tc);
  memset (npcm_changed, 0, sizeof npcm_changed);
  memset (covered, 0, sizeof covered);

  for (r = 0; r < npcm_tile_perrow; r++)
    for (c = 0; c < npcm_tile_perline; c++)
      if (hegel_draw_bool (tc)) {
        npcm_changed[r][c] = true;
        nchanged++;
      }

  snprintf (note, sizeof note, "%ux%u, %u/%u tiles changed", width, height,
            nchanged, npcm_tile_perline * npcm_tile_perrow);
  hegel_note (tc, note);

  npcm_video_get_rect_list (&h.video, 0);

  head = &h.video.list[0];
  cnt = 0;
  list_for_each_entry (rl, head, list) {
    HEGEL_ASSERT (npcm_mark_rect (&h, &rl->clip.c, covered, why, sizeof why),
                  "malformed output rectangle: %s", why);
    cnt++;
  }
  HEGEL_ASSERT ((unsigned) cnt == h.video.rect_cnt,
                "rect_cnt=%u but the list holds %d rectangles", h.video.rect_cnt, cnt);

  for (r = 0; r < npcm_tile_perrow; r++)
    for (c = 0; c < npcm_tile_perline; c++)
      HEGEL_ASSERT (covered[r][c] == npcm_changed[r][c],
                    "tile (row %u, col %u): changed=%d but covered=%d", r, c,
                    npcm_changed[r][c], covered[r][c]);

  listed = (unsigned) npcm_free_list (&h);
  HEGEL_ASSERT ((unsigned) cnt == listed, "walked %d rects but freed %u", cnt, listed);
  HEGEL_ASSERT (npcm_live == 0, "rect_list leak: %ld still allocated", npcm_live);
}

int main (void)
{
  hegel_run_test_n (test_rect_cover, 2000);
  return 0;
}
