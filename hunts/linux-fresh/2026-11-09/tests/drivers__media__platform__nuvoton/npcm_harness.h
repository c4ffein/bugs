/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* npcm_harness.h: a changed-tile diff table behind the reproduced rect-table
** helpers, plus the model (which tiles a correct encoder must cover) and the
** coverage oracle. */

#ifndef NPCM_HARNESS_H
#define NPCM_HARNESS_H

#include "npcm_rect_repro.c"

#define NPCM_MAXTILE 32                 /* width/height <= 512 -> <= 32 tiles, one diff word */

static bool npcm_changed[NPCM_MAXTILE][NPCM_MAXTILE];  /* [row][col] */
static unsigned int npcm_tile_perline, npcm_tile_perrow;

/* regmap read: reg = 64*row + 4*word; one word (BITMAP_SIZE bits) = 32 columns. */
static int npcm_diff_read_impl (unsigned int reg, unsigned int *val)
{
  unsigned int row = reg / 64;
  unsigned int word = (reg % 64) / 4;
  unsigned int base = word * 32, b;
  u32 v = 0;
  for (b = 0; b < 32; b++) {
    unsigned int col = base + b;
    if (row < npcm_tile_perrow && col < npcm_tile_perline && npcm_changed[row][col])
      v |= (1u << b);
  }
  *val = v;
  return 0;
}

struct npcm_harness {
  struct npcm_video video;
  unsigned int width, height;
};

static void npcm_setup (struct npcm_harness *h, unsigned int width, unsigned int height,
                        hegel_testcase *tc)
{
  int i;
  npcm_live = 0;
  npcm_diff_read = npcm_diff_read_impl;
  memset (h, 0, sizeof *h);
  h->width = width;
  h->height = height;
  h->video.active_timings.width = width;
  h->video.active_timings.height = height;
  h->video.vcd_regmap = (struct regmap *) h;   /* non-NULL; reads go through the hook */
  for (i = 0; i < VIDEO_MAX_FRAME; i++)
    INIT_LIST_HEAD (&h->video.list[i]);
  npcm_tile_perline = (width + RECT_W - 1) / RECT_W;
  npcm_tile_perrow = (height + RECT_H - 1) / RECT_H;
  (void) tc;
}

/* Free the rect_list nodes left on list[0]; returns their count. */
static int npcm_free_list (struct npcm_harness *h)
{
  struct list_head *head = &h->video.list[0];
  int n = 0;
  while (!list_empty (head)) {
    struct list_head *e = head->next;
    struct rect_list *rl = list_entry (e, struct rect_list, list);
    e->prev->next = e->next;
    e->next->prev = e->prev;
    kfree (rl);
    n++;
  }
  return n;
}

/* Mark, in covered[][], every tile whose 16x16 origin lies inside rect r.
** Returns false and fills why if r is malformed (misaligned, out of bounds,
** empty). */
static bool npcm_mark_rect (struct npcm_harness *h, const struct v4l2_rect *r,
                            bool covered[NPCM_MAXTILE][NPCM_MAXTILE], char *why, size_t whyn)
{
  int tx0, ty0, tx, ty;
  if (r->width == 0 || r->height == 0) {
    snprintf (why, whyn, "rect (%d,%d %ux%u) has zero extent", r->left, r->top,
              r->width, r->height);
    return false;
  }
  if (r->left < 0 || r->top < 0 || (r->left % RECT_W) || (r->top % RECT_H)) {
    snprintf (why, whyn, "rect origin (%d,%d) not a tile corner", r->left, r->top);
    return false;
  }
  if ((unsigned) r->left + r->width > h->width || (unsigned) r->top + r->height > h->height) {
    snprintf (why, whyn, "rect (%d,%d %ux%u) exceeds the %ux%u frame", r->left, r->top,
              r->width, r->height, h->width, h->height);
    return false;
  }
  tx0 = r->left / RECT_W;
  ty0 = r->top / RECT_H;
  for (ty = ty0; (unsigned) ty * RECT_H < (unsigned) r->top + r->height; ty++)
    for (tx = tx0; (unsigned) tx * RECT_W < (unsigned) r->left + r->width; tx++)
      covered[ty][tx] = true;
  return true;
}

#endif /* NPCM_HARNESS_H */
