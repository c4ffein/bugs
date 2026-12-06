/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  ubifs_scan() and everything under it
** Property:  for a LEB that was written properly and then damaged, ubifs_scan
**            (1) touches nothing outside its leb_size-byte scan buffer
**                (ASan) and trips no ubifs_assert;
**            (2) returns either a scan result or ERR_PTR(-EUCLEAN), no
**                other error (no allocation or read fails here);
**            (3) on success, lists only whole nodes the medium really holds
**                (in bounds, 8-byte aligned, in order, not overlapping, a
**                known non-padding type, a length that type allows, a good
**                checksum, fields equal to the header's) and reports an
**                endpt that is min. I/O aligned with nothing but 0xFF after
**                it;
**            (4) gives the same verdict and the same node list with quiet
**                set and cleared;
**            (5) leaves nothing allocated once the result is destroyed.
** Contract:  scan.c:239-253 ("Returns the scanned information in case of
**            success and, %-EUCLEAN if the LEB neads recovery"; quiet only
**            silences messages); scan.c:148-152 ("all the nodes are
**            protected by CRC checksums"); ubifs.h kernel-doc of struct
**            ubifs_scan_leb (@endpt: "end point (and therefore the start of
**            empty space)").  replay.c and recovery.c act on -EUCLEAN and
**            on nothing else; gc.c:536 and lprops.c:1103 move and account
**            every listed node by snod->offs and snod->len.
** Inputs:    the content of a LEB is untrusted: it comes off the flash
**            after power cuts, bit rot or from a foreign image.  A layout
**            as in test_scan_model.c, then 1..4 damages: bytes overwritten,
**            a header field (length, type, group type, sequence number) of
**            a written node changed with the checksum redone, everything
**            from some point erased (power cut), a run of 0x00 / 0xCE /
**            0xFF, a checksummed padding node with a pad_len of its own
**            (below 2^30), a bare node magic.
** Would catch: a damaged node listed as valid (no_chk_data_crc honoured
**            during a scan, a length check that lets a node run past the
**            LEB end); an endpt inside garbage; an out-of-bounds read while
**            dumping the corruption (quiet = 0 path); a verdict that
**            depends on quiet; scan nodes leaked on the error paths.
** Artifact risk: pad_len values that make offs + 28 + pad_len exceed
**            INT_MAX are left to test_pad_node_bounds.c and kept out of the
**            planted padding nodes here, so this test stays informative if
**            that one is red.  (A damaged node can still turn into a
**            padding node by chance; a red with a huge pad_len in the
**            report is that other finding.)  ubifs_dump_node is a no-op in
**            the shim: the dumping code of debug.c is not under test. */
#include "common.h"

/* A position for a damage of n bytes: mostly inside what was written. */
static int draw_pos (hegel_testcase *tc, const struct ubifs_info *c,
                     const struct hunt_layout *L, int n)
{
  int lo = L->start, hi = L->end + 64;

  if (hi > c->leb_size - n)
    hi = c->leb_size - n;
  if (lo > hi)
    lo = hi;
  return hegel_draw_int (tc, lo, hi);
}

/* A new value for the length field of a node written at x->offs. */
static uint32_t draw_len_field (hegel_testcase *tc, const struct ubifs_info *c,
                                const struct hunt_snod *x, int room)
{
  int lo, hi;

  hunt_type_range (c, x->type, &lo, &hi);
  switch (hegel_draw_int (tc, 0, 7)) {
  case 0:
    return (uint32_t) hegel_draw_int (tc, 0, 32);
  case 1:
    return (uint32_t) (lo + hegel_draw_int (tc, -2, 2));
  case 2:
    return (uint32_t) (hi + hegel_draw_int (tc, -2, 2));
  case 3:
    return (uint32_t) (room + hegel_draw_int (tc, -9, 9));
  case 4:
    return (uint32_t) INT_MAX - (uint32_t) hegel_draw_int (tc, 0, room + 64);
  case 5:
    return 0x80000000u + (uint32_t) hegel_draw_int (tc, 0, 16);
  case 6:
    return 0xFFFFFFFFu - (uint32_t) hegel_draw_int (tc, 0, 16);
  default:                      /* lo <= x->len <= room: the node was written there */
    return (uint32_t) hegel_draw_int (tc, lo, hi < room ? hi : room);
  }
}

static void damage (hegel_testcase *tc, struct hunt_env *e, const struct hunt_layout *L)
{
  struct ubifs_info *c = &e->c;
  uint8_t *          img = e->flash;

  switch (hegel_draw_int (tc, 0, 5)) {
  case 0: {                     /* a few bytes overwritten */
    uint8_t tmp[8];
    int     n = hegel_draw_bytes (tc, 1, 8, tmp, (int) sizeof (tmp));
    int     at = draw_pos (tc, c, L, n);

    memcpy (img + at, tmp, (size_t) n);
    break;
  }
  case 1: {                     /* a header field of a written node, checksum redone */
    const struct hunt_snod *x;
    uint8_t *               p;
    int                     room;
    uint32_t                len;

    if (L->n == 0)
      break;
    x = &L->nodes[hegel_draw_int (tc, 0, L->n - 1)];
    p = img + x->offs;
    room = c->leb_size - x->offs;
    len = (uint32_t) x->len;
    switch (hegel_draw_int (tc, 0, 3)) {
    case 0:
      len = draw_len_field (tc, c, x, room);
      hunt_put_le32 (p + HUNT_CH_LEN, len);
      break;
    case 1:
      p[HUNT_CH_TYPE] = (uint8_t) hegel_draw_int (tc, 0, 255);
      break;
    case 2:
      p[HUNT_CH_TYPE + 1] = (uint8_t) hegel_draw_int (tc, 0, 255);
      break;
    default:
      hunt_put_le32 (p + HUNT_CH_SQNUM, (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX));
      hunt_put_le32 (p + HUNT_CH_SQNUM + 4, (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX));
      break;
    }
    /* a checksum can only be redone over bytes the LEB has */
    if (len >= 24 && len <= (uint32_t) room)
      hunt_seal (p, (int) len);
    break;
  }
  case 2: {                     /* power cut: nothing written from here on */
    int at = draw_pos (tc, c, L, 0);

    memset (img + at, 0xFF, (size_t) (c->leb_size - at));
    break;
  }
  case 3: {                     /* a run of one byte value */
    static const uint8_t vals[] = { 0x00, UBIFS_PADDING_BYTE, 0xFF };
    int                  n = hegel_draw_int (tc, 1, 64);
    int                  at = draw_pos (tc, c, L, n);
    int                  v = hegel_draw_int (tc, 0, 3);
    uint8_t              b = v < 3 ? vals[v] : (uint8_t) hegel_draw_int (tc, 0, 255);

    memset (img + at, b, (size_t) n);
    break;
  }
  case 4: {                     /* a checksummed padding node with its own pad_len */
    int      at = draw_pos (tc, c, L, 28) & ~7;
    int      room = c->leb_size - at;
    uint32_t pad_len;

    switch (hegel_draw_int (tc, 0, 2)) {
    case 0:
      pad_len = (uint32_t) hegel_draw_int (tc, 0, 64);
      break;
    case 1: {
      int v = room - 28 + hegel_draw_int (tc, -16, 16);

      pad_len = (uint32_t) (v < 0 ? 0 : v);
      break;
    }
    default:
      pad_len = (uint32_t) hegel_draw_int (tc, 0, (1 << 30) - 1);
      break;
    }
    ubifs_pad (c, img + at, 28);
    hunt_put_le32 (img + at + 24, pad_len);
    hunt_seal (img + at, 28);
    break;
  }
  default: {                    /* a node magic in front of whatever is there */
    int at = draw_pos (tc, c, L, 4) & ~7;

    hunt_put_le32 (img + at, UBIFS_NODE_MAGIC);
    break;
  }
  }
}

static void test_scan_robust (hegel_testcase *tc)
{
  struct hunt_env *      e = hunt_env_new (tc, false);
  struct ubifs_info *    c = &e->c;
  int                    start = hunt_draw_start (tc, c);
  struct hunt_layout *   L = hegel_alloc (tc, sizeof (*L));
  struct ubifs_scan_leb *res[2];
  uint8_t *              sbuf[2];
  int                    n_damage;
  char                   note[160];

  hunt_build_layout (tc, e, start, hegel_draw_bool (tc), L);
  n_damage = hegel_draw_int (tc, 1, 4);
  for (int i = 0; i < n_damage; i++)
    damage (tc, e, L);

  snprintf (note, sizeof (note),
            "leb_size %d, min_io %d, start %d, %d nodes written up to %d, %d damages",
            c->leb_size, c->min_io_size, start, L->n, L->end, n_damage);
  hegel_note (tc, note);

  for (int quiet = 1; quiet >= 0; quiet--) {
    int k = 1 - quiet;          /* res[0]: quiet, res[1]: with messages */

    sbuf[k] = hunt_sbuf_new (c);
    res[k] = ubifs_scan (c, e->lnum, start, sbuf[k], quiet);
    if (IS_ERR (res[k])) {
      HEGEL_ASSERT_EQ (PTR_ERR (res[k]), -EUCLEAN, "quiet %d", quiet);
    } else {
      hunt_check_sleb (c, res[k], sbuf[k], e->lnum, start);
      HEGEL_ASSERT_BYTES_EQ (sbuf[k] + start, e->flash + start,
                             (size_t) (c->leb_size - start));
    }
  }

  HEGEL_ASSERT (IS_ERR (res[0]) == IS_ERR (res[1]),
                "quiet scan %s, scan with messages %s",
                IS_ERR (res[0]) ? "failed" : "succeeded",
                IS_ERR (res[1]) ? "failed" : "succeeded");
  if (!IS_ERR (res[0])) {
    struct list_head *a = res[0]->nodes.next, *b = res[1]->nodes.next;

    HEGEL_ASSERT_EQ (res[0]->nodes_cnt, res[1]->nodes_cnt);
    HEGEL_ASSERT_EQ (res[0]->endpt, res[1]->endpt);
    while (a != &res[0]->nodes && b != &res[1]->nodes) {
      struct ubifs_scan_node *x = list_entry (a, struct ubifs_scan_node, list);
      struct ubifs_scan_node *y = list_entry (b, struct ubifs_scan_node, list);

      HEGEL_ASSERT (x->offs == y->offs && x->len == y->len && x->type == y->type,
                    "quiet: node at %d len %d type %d; with messages: at %d len %d type %d",
                    x->offs, x->len, x->type, y->offs, y->len, y->type);
      a = a->next;
      b = b->next;
    }
    ubifs_scan_destroy (res[0]);
    ubifs_scan_destroy (res[1]);
  }
  HEGEL_ASSERT_EQ (hunt_live_allocs, 0, "allocations left after both scans");
  free (sbuf[0]);
  free (sbuf[1]);
}

int main (void)
{
  hegel_run_test_n (test_scan_robust, 2000);
  return 0;
}
