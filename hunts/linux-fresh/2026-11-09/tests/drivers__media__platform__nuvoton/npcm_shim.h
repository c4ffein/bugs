/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* npcm_shim.h: the userspace stand-ins the reproduced npcm-video rect-table
** functions need (npcm_rect_repro.c).  A full #include of the 1840-line
** drivers/media/platform/nuvoton/npcm-video.c would pull in the entire V4L2,
** videobuf2 and regmap stack by value, so only the self-contained rect-table
** static helpers are exercised, reproduced verbatim in the GPL file beside
** this one (brief rule 6 fallback).
**
** What this models: counted kzalloc/kfree (so a dropped rect_list shows up as
** a leak under LSan and in kshim_live), a fake VCD "diff table" regmap whose
** reads return a drawn per-tile changed bitmap, and the bitmap / list / struct
** stand-ins the helpers touch. */

#ifndef NPCM_SHIM_H
#define NPCM_SHIM_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>

#include "hegel_c.h"

typedef int32_t  __s32;
typedef uint32_t __u32;
typedef uint16_t u16;
typedef uint32_t u32;

#define VIDEO_MAX_FRAME 32
#define RECT_W     16
#define RECT_H     16
#define BITMAP_SIZE 32
#define VCD_DIFF_TBL 0x0000
#define ENOMEM 12

/* ---- counted allocation ---- */
static long npcm_live;
static void *npcm_zalloc (size_t n)
{
  void *p = calloc (1, n ? n : 1);
  if (p)
    npcm_live++;
  return p;
}
static void npcm_kfree (void *p)
{
  if (!p)
    return;
  free (p);
  npcm_live--;
}
#define kzalloc_obj(x, ...) ((typeof (&(x))) npcm_zalloc (sizeof (x)))
#define kfree(p) npcm_kfree ((void *) (p))

#define dev_err(dev, ...) ((void) (dev))

/* ---- list ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void list_add_tail (struct list_head *n, struct list_head *h)
{
  n->prev = h->prev;
  n->next = h;
  h->prev->next = n;
  h->prev = n;
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#define list_for_each_entry(pos, head, member) \
  for (pos = list_entry ((head)->next, typeof (*pos), member); \
       &pos->member != (head); \
       pos = list_entry (pos->member.next, typeof (*pos), member))

/* ---- the diff-table regmap: a hook the harness installs ---- */
struct regmap { int dummy; };
static int (*npcm_diff_read) (unsigned int reg, unsigned int *val);
static inline int regmap_read (struct regmap *map, unsigned int reg, unsigned int *val)
{
  (void) map;
  return npcm_diff_read (reg, val);
}

/* ---- bitmap (BITMAP_SIZE == 32, one word) ---- */
static inline void bitmap_from_arr32 (unsigned long *bitmap, const u32 *buf, unsigned int nbits)
{
  (void) nbits;
  bitmap[0] = buf[0];
}
#define DECLARE_BITMAP(name, bits) unsigned long name[((bits) + 63) / 64]
#define for_each_set_bit(bit, addr, size) \
  for ((bit) = 0; (bit) < (size); (bit)++) \
    if (((addr)[(bit) / 64] >> ((bit) % 64)) & 1UL)

/* ---- v4l2 bits the helpers read ---- */
struct v4l2_bt_timings { u32 width; u32 height; };

/* struct npcm_video stand-in: only the fields the rect-table helpers use. */
struct npcm_video {
  struct regmap *vcd_regmap;
  void *dev;
  struct v4l2_bt_timings active_timings;
  unsigned int rect_cnt;
  struct list_head list[VIDEO_MAX_FRAME];
  unsigned int rect[VIDEO_MAX_FRAME];
};

#endif /* NPCM_SHIM_H */
