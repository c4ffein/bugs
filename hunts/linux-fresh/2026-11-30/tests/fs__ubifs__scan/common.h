/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared harness for the fs/ubifs/scan.c tests.
**
** What is compiled (one translation unit per test, ASan + UBSan on all of
** it), in this order:
**   shim/ubifs_shim.h          stands in for fs/ubifs/ubifs.h + debug.h
**   $(KERNEL)/fs/ubifs/ubifs-media.h, key.h    the real ones (from the shim)
**   $(KERNEL)/fs/ubifs/io.c    the real ubifs_check_node, ubifs_leb_read,
**                              ubifs_pad, ubifs_prepare_node, ubifs_crc_node
**   $(KERNEL)/fs/ubifs/scan.c  the target
**
** scan.c and io.c say `#include "ubifs.h"`, which finds the real header
** next to them; __UBIFS_H__ (its include guard) is defined first, so it
** expands to nothing.
**
** A test that defines HUNT_NO_IO_C before including this file leaves io.c
** out and gets stand-ins for the two io.c functions scan.c calls: that
** test builds even if a symbol io.c needs turned out to be missing from the
** shim (nothing was compiled the day this was written).
**
** The medium is one logical eraseblock, hunt_flash[0 .. leb_size): the
** ubi_read () below copies from it, as UBI would.
*/
#ifndef HUNT_UBIFS_SCAN_COMMON_H
#define HUNT_UBIFS_SCAN_COMMON_H

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

#define __UBIFS_H__             /* the real fs/ubifs/ubifs.h becomes empty */
#include "ubifs_shim.h"

/* ---- ubifs_assert ---- */

static void hunt_assert_failed (const char *expr, const char *file, int line)
{
  char        origin[256], msg[512];
  const char *base = strrchr (file, '/');

  base = base ? base + 1 : file;
  snprintf (origin, sizeof (origin), "ubifs_assert at %s:%d", base, line);
  snprintf (msg, sizeof (msg), "ubifs_assert (%s) failed at %s:%d", expr, base, line);
  hegel_fail_with_origin (origin, msg);
}

/* ---- the medium (UBI) ---- */

static const uint8_t *hunt_flash;       /* the LEB as stored */
static int            hunt_flash_size;
static int            hunt_read_err;    /* 0, -EBADMSG (data still returned), or a hard error */
static int            hunt_read_calls;

/* As ubi_leb_read (): -EINVAL outside the LEB; on -EBADMSG the data is
** still returned; any other error returns no data. */
static int ubi_read (struct ubi_volume_desc *desc, int lnum, char *buf, int offset, int len)
{
  hunt_read_calls++;
  if (offset < 0 || len < 0 || offset > hunt_flash_size || len > hunt_flash_size - offset)
    return -EINVAL;
  if (hunt_read_err && hunt_read_err != -EBADMSG)
    return hunt_read_err;
  if (len > 0)
    memcpy (buf, hunt_flash + offset, (size_t) len);
  return hunt_read_err;
}

/* Never reached by these tests (nothing here writes through UBI). */
static int ubi_leb_write (struct ubi_volume_desc *desc, int lnum, const void *buf,
                          int offset, int len) { return 0; }
static int ubi_leb_change (struct ubi_volume_desc *desc, int lnum, const void *buf,
                           int len) { return 0; }
static int ubi_leb_unmap (struct ubi_volume_desc *desc, int lnum) { return 0; }
static int ubi_leb_map (struct ubi_volume_desc *desc, int lnum) { return 0; }
static int ubi_is_mapped (struct ubi_volume_desc *desc, int lnum) { return 1; }

/* ---- the kernel code ---- */

#ifndef HUNT_NO_IO_C
#include "io.c"
#else
/* Stand-ins for the two io.c functions scan.c calls.  A HUNT_NO_IO_C test
** never puts a node magic in front of scan.c, so ubifs_check_node () is
** not reached; if it is, the test setup is wrong. */
int ubifs_check_node (const struct ubifs_info *c, const void *buf, int len,
                      int lnum, int offs, int quiet, int must_chk_crc)
{
  hegel_health_fail ("HUNT_NO_IO_C test reached ubifs_check_node ()");
  return -EUCLEAN;
}

int ubifs_leb_read (const struct ubifs_info *c, int lnum, void *buf, int offs,
                    int len, int even_ebadmsg)
{
  return ubi_read (c->ubi, lnum, buf, offs, len);
}
#endif

#include "scan.c"

/* ---- byte-level view of the format, independent of the kernel's structs ----
** Common header (ubifs-media.h, struct ubifs_ch): magic @0, crc @4,
** sqnum @8, len @16, node_type @20, group_type @21; a key, when the node
** has one, starts right after the header at @24. */

#define HUNT_CH_CRC   4
#define HUNT_CH_SQNUM 8
#define HUNT_CH_LEN   16
#define HUNT_CH_TYPE  20
#define HUNT_CH_KEY   24

_Static_assert (sizeof (struct ubifs_ch) == 24, "common header is 24 bytes");
_Static_assert (offsetof (struct ubifs_ch, len) == HUNT_CH_LEN, "len offset");
_Static_assert (offsetof (struct ubifs_ch, node_type) == HUNT_CH_TYPE, "type offset");
_Static_assert (sizeof (struct ubifs_pad_node) == 28, "padding node is 28 bytes");

static uint32_t hunt_le32 (const uint8_t *p)
{
  return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

static uint64_t hunt_le64 (const uint8_t *p)
{
  return (uint64_t) hunt_le32 (p) | (uint64_t) hunt_le32 (p + 4) << 32;
}

static void hunt_put_le32 (uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t) v;
  p[1] = (uint8_t) (v >> 8);
  p[2] = (uint8_t) (v >> 16);
  p[3] = (uint8_t) (v >> 24);
}

/* The node checksum, bit at a time: CRC-32 (reflected 0xEDB88320) from
** 0xFFFFFFFF over everything after the crc field, not inverted.  Kept
** apart from shim/linux/crc32.h so the checker does not share code with
** what the kernel code calls. */
static uint32_t hunt_crc32_bitwise (const uint8_t *p, size_t n)
{
  uint32_t crc = 0xFFFFFFFFu;

  for (size_t i = 0; i < n; i++) {
    crc ^= p[i];
    for (int k = 0; k < 8; k++)
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return crc;
}

/* Recompute the checksum of the node at p, whose length is len. */
static void hunt_seal (uint8_t *p, int len)
{
  hunt_put_le32 (p + HUNT_CH_CRC, hunt_crc32_bitwise (p + 8, (size_t) len - 8));
}

/* ---- the file system description object ---- */

struct hunt_env {
  struct ubifs_info       c;
  struct super_block      sb;
  struct ubifs_stats_info stats;
  uint8_t *               flash;        /* c.leb_size bytes, 0xFF (erased) to begin with */
  int                     lnum;
};

/* A geometry the kernel accepts (super.c, init_constants_early): min. I/O
** unit a power of two >= 8, LEB size a multiple of it and >= 15 KiB.
** early: the node length table as it is before the superblock is read. */
static struct hunt_env *hunt_env_new (hegel_testcase *tc, bool early)
{
  struct hunt_env *  e = hegel_alloc (tc, sizeof (*e));
  struct ubifs_info *c = &e->c;
  int                shift = hegel_draw_int (tc, 3, 11);
  int                min_io = 1 << shift;
  int                units_lo = (UBIFS_MIN_LEB_SZ + min_io - 1) / min_io;
  int                units = hegel_draw_int (tc, units_lo, units_lo + 4096 / min_io);

  c->vfs_sb = &e->sb;
  c->stats = &e->stats;
  c->min_io_size = min_io;
  c->max_write_size = min_io;
  c->max_write_shift = shift;
  c->leb_size = units * min_io;
  c->leb_start = 0;
  c->leb_cnt = 1024;
  c->max_sqnum = hegel_draw_u64 (tc, 0, 1ULL << 40);
  c->key_fmt = UBIFS_SIMPLE_KEY_FMT;
  c->key_hash = key_r5_hash;
  c->key_len = UBIFS_SK_LEN;
  c->hash_len = 0;
  c->fanout = 8;
  /* Scans always check the CRC (must_chk_crc), whatever this option says. */
  c->no_chk_data_crc = hegel_draw_bool (tc);
  ubifs_shim_init_ranges (c, early);

  e->lnum = hegel_draw_int (tc, 0, c->leb_cnt - 1);
  e->flash = hegel_alloc (tc, (size_t) c->leb_size);
  memset (e->flash, 0xFF, (size_t) c->leb_size);

  hunt_flash = e->flash;
  hunt_flash_size = c->leb_size;
  hunt_read_err = 0;
  hunt_read_calls = 0;
  hunt_live_allocs = 0;
  hunt_alloc_seq = 0;
  hunt_fail_at = -1;
  hunt_err_msgs = 0;
  return e;
}

/* Where a scan starts: 8-byte aligned, 0 .. leb_size (replay.c takes it
** from a reference node and accepts exactly that; most callers pass 0). */
static int hunt_draw_start (hegel_testcase *tc, const struct ubifs_info *c)
{
  int units = c->leb_size / 8;

  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    return 0;
  case 1:                       /* the last 512 bytes, down to nothing left */
    return 8 * hegel_draw_int (tc, units - 64, units);
  case 2:                       /* on a min. I/O unit */
    return c->min_io_size * hegel_draw_int (tc, 0, c->leb_size / c->min_io_size);
  default:
    return 8 * hegel_draw_int (tc, 0, units);
  }
}

/* An exact-size heap copy target for a scan: ASan sees any access outside
** [sbuf, sbuf + leb_size).  The fill is not 0xFF, not 0xCE and not part of
** the node magic, so stale buffer content can never look like media. */
static uint8_t *hunt_sbuf_new (const struct ubifs_info *c)
{
  uint8_t *sbuf = malloc ((size_t) c->leb_size);

  if (!sbuf)
    abort ();
  memset (sbuf, 0xA5, (size_t) c->leb_size);
  return sbuf;
}

/* ---- node types and their lengths ---- */

static const int hunt_scan_types[] = {
  UBIFS_INO_NODE, UBIFS_DATA_NODE, UBIFS_DENT_NODE, UBIFS_XENT_NODE,
  UBIFS_TRUN_NODE, UBIFS_SB_NODE, UBIFS_MST_NODE, UBIFS_REF_NODE,
  UBIFS_IDX_NODE, UBIFS_CS_NODE, UBIFS_ORPH_NODE, UBIFS_AUTH_NODE,
  UBIFS_SIG_NODE,
};
#define HUNT_N_SCAN_TYPES ((int) (sizeof (hunt_scan_types) / sizeof (hunt_scan_types[0])))

static void hunt_type_range (const struct ubifs_info *c, int type, int *lo, int *hi)
{
  if (c->ranges[type].max_len == 0) {
    *lo = *hi = c->ranges[type].len;
  } else {
    *lo = c->ranges[type].min_len;
    *hi = c->ranges[type].max_len;
  }
}

/* "The key is in the same place in all keyed nodes" (scan.c:203). */
static bool hunt_type_has_key (int type)
{
  return type == UBIFS_INO_NODE || type == UBIFS_DENT_NODE || type == UBIFS_XENT_NODE
         || type == UBIFS_DATA_NODE;
}

static void hunt_fill (uint8_t *p, int len, uint32_t seed)
{
  for (int i = 0; i < len; i++) {
    seed = seed * 1664525u + 1013904223u;
    p[i] = (uint8_t) (seed >> 24);
  }
}

/* ---- what a scan must report for one node ---- */

struct hunt_snod {
  int      offs;
  int      len;
  int      type;
  uint64_t sqnum;
  uint32_t k0, k1;              /* the key words, when the type has a key */
};

#define HUNT_MAX_NODES 32

struct hunt_layout {
  int              start;       /* where the scan starts */
  int              end;         /* first byte after the last thing written */
  int              n;
  struct hunt_snod nodes[HUNT_MAX_NODES];
};

#ifndef HUNT_NO_IO_C

/* Write one node of the given type and length at img + at, the way the
** kernel does: the caller fills type and body, ubifs_prepare_node () (io.c)
** fills magic, length, sequence number, group type and the checksum.  The
** up-to-7 bytes between the node end and the next 8-byte boundary hold
** rubbish, as io.c's header comment says they may.  What a scan must then
** report is read back from the image bytes. */
static void hunt_put_node (hegel_testcase *tc, struct ubifs_info *c, uint8_t *img,
                           int at, int type, int len, struct hunt_snod *out)
{
  uint8_t *p = img + at;
  uint32_t seed = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);

  hunt_fill (p, ALIGN (len, 8), seed);
  p[HUNT_CH_TYPE] = (uint8_t) type;
  ubifs_prepare_node (c, p, len, 0);

  out->offs = at;
  out->len = len;
  out->type = type;
  out->sqnum = hunt_le64 (p + HUNT_CH_SQNUM);
  /* Only keyed nodes have bytes at @24: a bare 24-byte authentication node
  ** may end exactly at the LEB end, and reading a key there would be this
  ** harness running off the image, not the kernel. */
  out->k0 = out->k1 = 0;
  if (hunt_type_has_key (type)) {
    out->k0 = hunt_le32 (p + HUNT_CH_KEY);
    out->k1 = hunt_le32 (p + HUNT_CH_KEY + 4);
  }
}

/* Fill e->flash from `start` with what UBIFS writes into a LEB: nodes at
** consecutive 8-byte aligned offsets, and padding (ubifs_pad (), io.c)
** either up to the next min. I/O unit, as a write-buffer sync leaves it, or
** over a gap of any 8-byte multiple, as the in-the-gaps commit leaves it.
** Padding only follows a node or the start, as in what the writers produce:
** two padding runs in a row could add up to a run of padding bytes no
** writer emits.  Everything after L->end stays erased (0xFF).
**
** sync_end: finish on a min. I/O unit boundary whatever was drawn, so the
** LEB is one a scan must accept. */
static void hunt_build_layout (hegel_testcase *tc, struct hunt_env *e, int start,
                               bool sync_end, struct hunt_layout *L)
{
  struct ubifs_info *c = &e->c;
  int                cur = start;
  int                items = hegel_draw_int (tc, 0, 24);
  bool               after_pad = false;

  L->start = start;
  L->n = 0;
  for (int i = 0; i < items && L->n < HUNT_MAX_NODES; i++) {
    int room = c->leb_size - cur;
    int kind;

    if (room < 8)
      break;
    kind = hegel_draw_int (tc, 0, 5);
    if (kind <= 3) {
      int type = hunt_scan_types[hegel_draw_int (tc, 0, HUNT_N_SCAN_TYPES - 1)];
      int lo, hi, len;

      hunt_type_range (c, type, &lo, &hi);
      if (lo > room)
        continue;
      if (hi > room)
        hi = room;              /* a node may end exactly at the LEB end */
      switch (hegel_draw_int (tc, 0, 3)) {
      case 0:
        len = lo;
        break;
      case 1:
        len = hi;
        break;
      default:
        len = hegel_draw_int (tc, lo, hi < lo + 600 ? hi : lo + 600);
        break;
      }
      hunt_put_node (tc, c, e->flash, cur, type, len, &L->nodes[L->n++]);
      cur += ALIGN (len, 8);
      after_pad = false;
    } else if (!after_pad) {
      int pad;

      if (kind == 4 || sync_end)
        pad = ALIGN (cur, c->min_io_size) - cur;
      else
        pad = 8 * hegel_draw_int (tc, 1, room / 8 < 64 ? room / 8 : 64);
      if (pad == 0)
        continue;
      ubifs_pad (c, e->flash + cur, pad);
      cur += pad;
      after_pad = true;
    }
  }
  if (!after_pad && (sync_end || hegel_draw_bool (tc))) {
    int pad = ALIGN (cur, c->min_io_size) - cur;

    if (pad > 0) {
      ubifs_pad (c, e->flash + cur, pad);
      cur += pad;
    }
  }
  L->end = cur;
}

#endif /* !HUNT_NO_IO_C */

/* ---- checks on a scan result ---- */

/* What every successful scan promises, whatever the LEB held (struct
** ubifs_scan_leb / ubifs_scan_node kernel-doc in ubifs.h): each listed node
** lies inside the LEB at an 8-byte aligned offset after the one before it,
** is a whole node the medium really holds (magic, a known non-padding type,
** a length that type allows, a good checksum), its fields say what its
** header says, and @endpt is where empty space starts: min. I/O aligned,
** and nothing but 0xFF from there to the LEB end. */
static void hunt_check_sleb (const struct ubifs_info *c, struct ubifs_scan_leb *sleb,
                             const uint8_t *sbuf, int lnum, int start)
{
  struct ubifs_scan_node *snod;
  long long               prev_end = start;
  int                     n = 0;

  HEGEL_ASSERT_EQ (sleb->lnum, lnum);
  HEGEL_ASSERT (sleb->buf == (const void *) sbuf, "sleb->buf is not the scan buffer");
  list_for_each_entry (snod, &sleb->nodes, list) {
    const uint8_t *p;
    int            lo, hi;

    n++;
    HEGEL_ASSERT (n <= sleb->nodes_cnt, "more nodes on the list than nodes_cnt = %d",
                  sleb->nodes_cnt);
    HEGEL_ASSERT_EQ (snod->offs & 7, 0, "node %d", n);
    HEGEL_ASSERT_GE (snod->offs, prev_end, "node %d overlaps what was scanned before it", n);
    HEGEL_ASSERT_GE (snod->len, (int) UBIFS_CH_SZ, "node %d at %d", n, snod->offs);
    HEGEL_ASSERT_LE ((long long) snod->offs + snod->len, c->leb_size,
                     "node %d at %d runs past the LEB end", n, snod->offs);
    HEGEL_ASSERT (snod->node == (const void *) (sbuf + snod->offs),
                  "node %d: snod->node is not sbuf + %d", n, snod->offs);
    p = sbuf + snod->offs;
    HEGEL_ASSERT_EQ (hunt_le32 (p), (uint32_t) UBIFS_NODE_MAGIC, "node %d at %d", n,
                     snod->offs);
    HEGEL_ASSERT_EQ (hunt_le32 (p + HUNT_CH_LEN), (uint32_t) snod->len, "node %d at %d", n,
                     snod->offs);
    HEGEL_ASSERT_EQ ((int) p[HUNT_CH_TYPE], snod->type, "node %d at %d", n, snod->offs);
    HEGEL_ASSERT (snod->type >= 0 && snod->type < UBIFS_NODE_TYPES_CNT
                  && snod->type != UBIFS_PAD_NODE,
                  "node %d at %d: type %d listed", n, snod->offs, snod->type);
    hunt_type_range (c, snod->type, &lo, &hi);
    HEGEL_ASSERT (snod->len >= lo && snod->len <= hi,
                  "node %d at %d: length %d outside %d..%d for type %d", n, snod->offs,
                  snod->len, lo, hi, snod->type);
    HEGEL_ASSERT_EQ (hunt_le32 (p + HUNT_CH_CRC),
                     hunt_crc32_bitwise (p + 8, (size_t) snod->len - 8),
                     "node %d at %d (type %d, len %d) has a bad checksum but was listed", n,
                     snod->offs, snod->type, snod->len);
    HEGEL_ASSERT_EQ (snod->sqnum, hunt_le64 (p + HUNT_CH_SQNUM), "node %d at %d", n,
                     snod->offs);
    if (hunt_type_has_key (snod->type)) {
      HEGEL_ASSERT_EQ (snod->key.u32[0], hunt_le32 (p + HUNT_CH_KEY), "node %d at %d", n,
                       snod->offs);
      HEGEL_ASSERT_EQ (snod->key.u32[1], hunt_le32 (p + HUNT_CH_KEY + 4), "node %d at %d", n,
                       snod->offs);
    } else {                    /* key.h, invalid_key_init () */
      HEGEL_ASSERT_EQ (snod->key.u32[0], 0xDEADBEAFu, "node %d at %d", n, snod->offs);
      HEGEL_ASSERT_EQ (snod->key.u32[1], (uint32_t) UBIFS_INVALID_KEY, "node %d at %d", n,
                       snod->offs);
    }
    prev_end = (long long) snod->offs + ALIGN (snod->len, 8);
  }
  HEGEL_ASSERT_EQ (n, sleb->nodes_cnt);
  HEGEL_ASSERT_GE (sleb->endpt, prev_end, "endpt is before the end of the last node");
  HEGEL_ASSERT_LE (sleb->endpt, c->leb_size);
  HEGEL_ASSERT_EQ (sleb->endpt % c->min_io_size, 0, "endpt %d, min. I/O unit %d", sleb->endpt,
                   c->min_io_size);
  for (int i = sleb->endpt; i < c->leb_size; i++)
    HEGEL_ASSERT (sbuf[i] == 0xFF, "byte %d is %#x: not empty space after endpt %d", i,
                  sbuf[i], sleb->endpt);
}

/* The scan lists exactly the nodes of the layout, in order, and ends where
** the layout ends. */
static void hunt_expect_layout (struct ubifs_scan_leb *sleb, const struct hunt_layout *L)
{
  struct ubifs_scan_node *snod;
  int                     i = 0;

  HEGEL_ASSERT_EQ (sleb->nodes_cnt, L->n, "start %d, end %d", L->start, L->end);
  list_for_each_entry (snod, &sleb->nodes, list) {
    const struct hunt_snod *x;

    HEGEL_ASSERT (i < L->n, "more than the %d nodes written were listed", L->n);
    x = &L->nodes[i];
    HEGEL_ASSERT_EQ (snod->offs, x->offs, "node %d", i);
    HEGEL_ASSERT_EQ (snod->len, x->len, "node %d at %d", i, x->offs);
    HEGEL_ASSERT_EQ (snod->type, x->type, "node %d at %d", i, x->offs);
    HEGEL_ASSERT_EQ (snod->sqnum, x->sqnum, "node %d at %d", i, x->offs);
    if (hunt_type_has_key (x->type)) {
      HEGEL_ASSERT_EQ (snod->key.u32[0], x->k0, "node %d at %d", i, x->offs);
      HEGEL_ASSERT_EQ (snod->key.u32[1], x->k1, "node %d at %d", i, x->offs);
    }
    i++;
  }
  HEGEL_ASSERT_EQ (i, L->n);
  HEGEL_ASSERT_EQ (sleb->endpt, L->end);
}

#endif /* HUNT_UBIFS_SCAN_COMMON_H */
