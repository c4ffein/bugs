/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared harness for the block/partitions/amiga.c tests.
**
** What is real: amiga.c and block/partitions/check.h (struct
** parsed_partitions, Sector, put_dev_sector, put_partition), compiled from
** the kernel checkout with the sanitizers.  check.h also includes
** "../blk.h", the block layer's private header; nothing amiga.c uses comes
** from it, so its include guard is defined here and its body is skipped.
**
** What stands in (this file, declarations in shim/linux/):
**   read_part_sector()  block/partitions/core.c:714.  Same decisions in the
**                       same order: a sector at or past the capacity sets
**                       access_beyond_eod and fails; an I/O error (injected
**                       by a test) fails without setting it; otherwise the
**                       caller gets a pointer to the 512 bytes of sector n
**                       and one reference in Sector.v.
**   folio_put()         drops that reference.  The harness counts them: a
**                       put without a read, a second put, or a reference
**                       still held when the probe returns is a failure.
**   the disk            a sparse table of 512-byte sectors (absent = zeros)
**                       under a capacity that can be far larger, standing in
**                       for the block device's page cache.  Each read hands
**                       out its own exact-size heap copy, so ASan sees any
**                       access outside the sector that was asked for; what
**                       the probe wrote to the copy goes back to the table
**                       at put time, as a write to a page-cache folio stays
**                       visible to whoever reads the sector next.
**   seq_buf_*()         lib/seq_buf.c semantics for the calls used.
**   pr_err / pr_warn    formatted into hunt.log.
**   the caller          hunt_state_new() sets up struct parsed_partitions the
**                       way check_partition() does (core.c:119-138).
**
** After put_dev_sector() the sector pointer is dead.  What the harness does
** with the copy then is the test's choice (hunt.put_mode): keep it readable
** until the probe returns (the default: what a page-cache folio that nobody
** reclaimed looks like), zero it, or free it.
*/
#ifndef AMIGA_HUNT_COMMON_H
#define AMIGA_HUNT_COMMON_H

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

#ifndef KERNEL_AMIGA_C
#error "build with -DKERNEL_AMIGA_C='\"<kernel>/block/partitions/amiga.c\"' (see Makefile)"
#endif

/* ---- the kernel code under test ---- */

#define BLK_INTERNAL_H                            /* block/blk.h: body skipped, see above */
#include KERNEL_AMIGA_C

/* ---- the disk ---- */

#define HUNT_PAGE_SIZE     4096                   /* check_partition's pp_buf size */
#define HUNT_MAX_SECTORS   160

#define HUNT_PUT_KEEP      0                      /* copy stays readable until the probe returns */
#define HUNT_PUT_ZERO      1                      /* copy is zeroed at put time, then kept */
#define HUNT_PUT_FREE      2                      /* copy is freed at put time (ASan: use-after-free) */

struct hunt_sector {
  sector_t            n;
  unsigned char       data[SECTOR_SIZE];
};

struct folio {                                    /* one read_part_sector() reference */
  unsigned char *     data;                       /* exact SECTOR_SIZE heap block, NULL once freed */
  sector_t            sector;
  int                 held;
  struct folio *      next;
};

static struct {
  sector_t            capacity;                   /* in 512-byte sectors, as get_capacity() */
  struct hunt_sector  sec[HUNT_MAX_SECTORS];
  int                 nsec;
  int                 put_mode;                   /* HUNT_PUT_* */
  int                 fail_read_at;               /* this read_part_sector call (0-based) is an I/O error; -1: none */
  int                 reads;                      /* read_part_sector calls */
  int                 live;                       /* references handed out and not put */
  struct folio *      folios;
  int                 messages;                   /* pr_err / pr_warn calls */
  char                log[4096];
  size_t              log_len;
} hunt;

static struct gendisk hunt_gendisk;

static
void
hunt_disk_new (
sector_t                    capacity,
const char *                disk_name)
{
  memset (&hunt, 0, sizeof hunt);
  hunt.capacity     = capacity;
  hunt.fail_read_at = -1;
  memset (&hunt_gendisk, 0, sizeof hunt_gendisk);
  snprintf (hunt_gendisk.disk_name, sizeof hunt_gendisk.disk_name, "%s", disk_name);
}

static
unsigned char *
hunt_sector_find (
sector_t                    n)
{
  int                 i;

  for (i = 0; i < hunt.nsec; i ++) {
    if (hunt.sec[i].n == n)
      return (hunt.sec[i].data);
  }
  return (NULL);
}

/* The bytes of sector n, for writing: the sector is created (zeroed) if the
** table does not hold it yet. */
static
unsigned char *
hunt_sector (
sector_t                    n)
{
  unsigned char *     p = hunt_sector_find (n);

  if (p != NULL)
    return (p);
  if (n >= hunt.capacity)
    hegel_health_fail ("harness: sector beyond the disk's capacity");
  if (hunt.nsec == HUNT_MAX_SECTORS)
    hegel_health_fail ("harness: HUNT_MAX_SECTORS is too small");
  hunt.sec[hunt.nsec].n = n;
  memset (hunt.sec[hunt.nsec].data, 0, SECTOR_SIZE);
  return (hunt.sec[hunt.nsec ++].data);
}

static
bool
hunt_all_zero (
const unsigned char *       p,
size_t                      n)
{
  size_t              i;

  for (i = 0; i < n; i ++) {
    if (p[i] != 0)
      return (false);
  }
  return (true);
}

/* ---- stand-ins the kernel code calls ---- */

void *
read_part_sector (
struct parsed_partitions *  state,
sector_t                    n,
Sector *                    p)
{
  const unsigned char * src;
  struct folio *      f;
  int                 idx = hunt.reads ++;

  if (n >= hunt.capacity) {
    state->access_beyond_eod = true;
    goto out;
  }
  if (idx == hunt.fail_read_at)                   /* read_mapping_folio() returned an error */
    goto out;

  f = malloc (sizeof *f);
  if (f == NULL)
    hegel_health_fail ("harness: out of memory");
  f->data = malloc (SECTOR_SIZE);
  if (f->data == NULL)
    hegel_health_fail ("harness: out of memory");
  src = hunt_sector_find (n);
  if (src != NULL)
    memcpy (f->data, src, SECTOR_SIZE);
  else
    memset (f->data, 0, SECTOR_SIZE);
  f->sector   = n;
  f->held     = 1;
  f->next     = hunt.folios;
  hunt.folios = f;
  hunt.live ++;
  p->v = f;
  return (f->data);
out:
  p->v = NULL;
  return (NULL);
}

void
folio_put (
struct folio *              f)
{
  if (f == NULL)
    hegel_fail ("put_dev_sector() on a Sector that read_part_sector() did not fill");
  if (! f->held)
    hegel_fail ("put_dev_sector() called twice for one read_part_sector()");
  f->held = 0;
  hunt.live --;
  /* The folio is the page cache: what was written through the pointer stays. */
  if ((hunt_sector_find (f->sector) != NULL) || ! hunt_all_zero (f->data, SECTOR_SIZE))
    memcpy (hunt_sector (f->sector), f->data, SECTOR_SIZE);
  if (hunt.put_mode == HUNT_PUT_ZERO)
    memset (f->data, 0, SECTOR_SIZE);
  if (hunt.put_mode == HUNT_PUT_FREE) {
    free (f->data);
    f->data = NULL;
  }
}

int
hunt_printk (
const char *                fmt,
...)
{
  char                line[512];
  size_t              len;
  size_t              room;
  va_list             ap;
  int                 n;

  line[0] = '\0';
  va_start (ap, fmt);
  n = vsnprintf (line, sizeof line, fmt, ap);
  va_end (ap);
  hunt.messages ++;
  len  = strlen (line);
  room = sizeof hunt.log - 1 - hunt.log_len;
  if (len > room)
    len = room;
  memcpy (hunt.log + hunt.log_len, line, len);
  hunt.log_len += len;
  hunt.log[hunt.log_len] = '\0';
  return (n);
}

void
seq_buf_init (
struct seq_buf *            s,
char *                      buf,
unsigned int                size)
{
  s->buffer = buf;
  s->size   = size;
  s->len    = 0;
  if (s->size)
    s->buffer[0] = '\0';
}

int
seq_buf_printf (
struct seq_buf *            s,
const char *                fmt,
...)
{
  va_list             ap;
  int                 len;

  if (s->len < s->size) {
    va_start (ap, fmt);
    len = vsnprintf (s->buffer + s->len, s->size - s->len, fmt, ap);
    va_end (ap);
    if ((len >= 0) && (s->len + (size_t) len < s->size)) {
      s->len += (size_t) len;
      return (0);
    }
  }
  s->len = s->size + 1;                           /* overflowed */
  return (-1);
}

int
seq_buf_puts (
struct seq_buf *            s,
const char *                str)
{
  size_t              len = strlen (str) + 1;     /* with its NUL, which must fit too */

  if ((s->len < s->size) && (len <= s->size - s->len)) {
    memcpy (s->buffer + s->len, str, len);
    s->len += len - 1;
    return (0);
  }
  s->len = s->size + 1;                           /* overflowed */
  return (-1);
}

const char *
seq_buf_str (
struct seq_buf *            s)
{
  if (s->size == 0)
    return ("");
  if (s->len < s->size)
    s->buffer[s->len] = '\0';
  else
    s->buffer[s->size - 1] = '\0';
  return (s->buffer);
}

/* ---- the caller: check_partition(), block/partitions/core.c:119-138 ---- */

static
struct parsed_partitions *
hunt_state_new (void)
{
  struct parsed_partitions * state = calloc (1, sizeof *state);
  size_t              n;

  if (state == NULL)
    hegel_health_fail ("harness: out of memory");
  state->parts         = calloc (DISK_MAX_PARTS, sizeof (state->parts[0]));
  state->pp_buf.buffer = malloc (HUNT_PAGE_SIZE);
  if ((state->parts == NULL) || (state->pp_buf.buffer == NULL))
    hegel_health_fail ("harness: out of memory");
  state->limit = DISK_MAX_PARTS;
  seq_buf_init (&state->pp_buf, state->pp_buf.buffer, HUNT_PAGE_SIZE);

  state->disk = &hunt_gendisk;
  snprintf (state->name, sizeof state->name, "%s", hunt_gendisk.disk_name);
  seq_buf_printf (&state->pp_buf, " %s:", state->name);
  n = strlen (state->name);
  if ((n > 0) && isdigit ((unsigned char) state->name[n - 1]))
    sprintf (state->name, "p");
  return (state);
}

static
void
hunt_state_free (
struct parsed_partitions *  state)
{
  struct folio *      f;
  struct folio *      next;

  for (f = hunt.folios; f != NULL; f = next) {
    next = f->next;
    free (f->data);
    free (f);
  }
  hunt.folios = NULL;
  free (state->pp_buf.buffer);
  free (state->parts);
  free (state);
}

/* What amiga_partition() owes its caller whatever is on the disk.  Returns
** the number of partition slots it filled. */
static
int
hunt_check_always (
struct parsed_partitions *  state,
int                         res)
{
  int                 m = 0;
  int                 i;

  HEGEL_ASSERT (hunt.live == 0,
                "amiga_partition() returned %d still holding %d sector reference(s): "
                "a read_part_sector() without its put_dev_sector()", res, hunt.live);
  HEGEL_ASSERT ((res == -1) || (res == 0) || (res == 1),
                "amiga_partition() returned %d; check_partition() knows <0, 0 and >0, "
                "the probes return -1, 0 or 1", res);
  HEGEL_ASSERT (state->pp_buf.len < state->pp_buf.size,
                "pp_buf overflowed: len %zu, size %zu", state->pp_buf.len, state->pp_buf.size);
  HEGEL_ASSERT_EQ (state->limit, DISK_MAX_PARTS);
  HEGEL_ASSERT_EQ (state->next, 0);

  while ((m + 1 < DISK_MAX_PARTS) && (state->parts[m + 1].size != 0))
    m ++;
  HEGEL_ASSERT (m <= 16, "%d partition slots filled; an RDB probe adds at most 16", m);
  for (i = 0; i < DISK_MAX_PARTS; i ++) {
    if ((i >= 1) && (i <= m)) {
      uint64_t            end;

      HEGEL_ASSERT (! __builtin_add_overflow ((uint64_t) state->parts[i].from,
                                              (uint64_t) state->parts[i].size, &end),
                    "slot %d: start %llu + size %llu wraps sector_t", i,
                    (unsigned long long) state->parts[i].from,
                    (unsigned long long) state->parts[i].size);
    }
    else {
      HEGEL_ASSERT ((state->parts[i].from == 0) && (state->parts[i].size == 0),
                    "slot %d is outside the %d slots filled in order from 1, yet holds "
                    "start %llu size %llu", i, m,
                    (unsigned long long) state->parts[i].from,
                    (unsigned long long) state->parts[i].size);
    }
    HEGEL_ASSERT ((state->parts[i].flags == 0) && ! state->parts[i].has_info,
                  "slot %d: flags %d has_info %d, the RDB probe sets neither", i,
                  state->parts[i].flags, (int) state->parts[i].has_info);
  }
  if (res == 0)
    HEGEL_ASSERT (m == 0, "returned 0 (not an RDB disk / no partition) with %d slot(s) filled", m);
  if (res == 1)
    HEGEL_ASSERT (m >= 1, "returned 1 (partitions found) with no slot filled");
  return (m);
}

/* ---- on-disk format, from the RDB specification (not from the kernel's
**      struct definitions, so a wrong offset there would show) ---- */

#define HUNT_RDB_MAGIC        0x5244534Bu         /* "RDSK" */
#define HUNT_PART_MAGIC       0x50415254u         /* "PART" */

/* Every block: longword 0 the ID, 1 the number of longwords the checksum
** covers, 2 the checksum (the covered longwords add up to 0, big-endian). */
#define HUNT_L_ID             0
#define HUNT_L_SUMMED         1
#define HUNT_L_CHKSUM         2
/* RigidDiskBlock */
#define HUNT_RDB_L_BLOCKBYTES 4                   /* bytes per device block */
#define HUNT_RDB_L_PARTLIST   7                   /* device block of the first PartitionBlock */
#define HUNT_RDB_L_CYLBLOCKS  36                  /* blocks per cylinder */
#define HUNT_RDB_L_TRASHED    55                  /* bytes 0xdc..0xdf, Documentation/filesystems/affs.rst */
/* PartitionBlock */
#define HUNT_PART_L_NEXT      4                   /* device block of the next one */
#define HUNT_PART_L_ENV       32                  /* DosEnvVec starts at byte 128 */
#define HUNT_DE_SURFACES      3                   /* heads */
#define HUNT_DE_SECSPERBLOCK  4
#define HUNT_DE_BLKSPERTRACK  5                   /* sectors per track */
#define HUNT_DE_RESERVED      6
#define HUNT_DE_LOWCYL        9
#define HUNT_DE_HIGHCYL       10
#define HUNT_DE_DOSTYPE       16

#define HUNT_RDB_SCAN         16                  /* the RDB is in one of the first 16 blocks */
#define HUNT_WALK_MAX         16                  /* amiga.c reads at most 16 partition blocks */

static
void
hunt_put_long (
unsigned char *             sec,
unsigned                    idx,
uint32_t                    v)
{
  sec[4 * idx]     = (unsigned char) (v >> 24);
  sec[4 * idx + 1] = (unsigned char) (v >> 16);
  sec[4 * idx + 2] = (unsigned char) (v >> 8);
  sec[4 * idx + 3] = (unsigned char) v;
}

static
uint32_t
hunt_get_long (
const unsigned char *       sec,
unsigned                    idx)
{
  return (((uint32_t) sec[4 * idx] << 24) | ((uint32_t) sec[4 * idx + 1] << 16) |
          ((uint32_t) sec[4 * idx + 2] << 8) | (uint32_t) sec[4 * idx + 3]);
}

/* Set the checksum longword so that the first n longwords add up to `want`
** (0 is a valid block).  n must cover the checksum longword: n >= 3. */
static
void
hunt_set_sum (
unsigned char *             sec,
unsigned                    n,
uint32_t                    want)
{
  uint32_t            sum = 0;
  unsigned            i;

  hunt_put_long (sec, HUNT_L_CHKSUM, 0);
  for (i = 0; i < n; i ++)
    sum += hunt_get_long (sec, i);
  hunt_put_long (sec, HUNT_L_CHKSUM, want - sum);
}

/* ---- generators ---- */

/* A 32-bit value, with the edges drawn on purpose. */
static
uint32_t
hunt_draw_u32_edge (
hegel_testcase *            tc)
{
  switch (hegel_draw_int (tc, 0, 5)) {
    case 0 :
      return ((uint32_t) hegel_draw_u64 (tc, 0, 8));
    case 1 :
      return ((uint32_t) hegel_draw_u64 (tc, 0xFFFDu, 0x10002u));
    case 2 :
      return ((uint32_t) hegel_draw_u64 (tc, 0x7FFFFFFDu, 0x80000002u));
    case 3 :
      return ((uint32_t) hegel_draw_u64 (tc, 0xFFFFFFFDu, 0xFFFFFFFFu));
    case 4 :
      return ((uint32_t) hegel_draw_u64 (tc, 0, 0xFFFFu));
    default :
      return ((uint32_t) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));
  }
}

#define HUNT_GEN_EDGE         1u                  /* geometry and block size around the 32/64-bit edges */
#define HUNT_GEN_ONLY_VALID   2u                  /* every chain node is a well-formed PART block */
#define HUNT_GEN_SMALL        4u                  /* capacity 16..96 sectors, never the 2^40 one */
#define HUNT_GEN_K_NONZERO    8u                  /* BlockBytes >= 512 (not with HUNT_GEN_EDGE) */

struct hunt_part {
  uint32_t            block;                      /* device block it lives in (sector = block * k) */
  uint32_t            id;                         /* longword 0: HUNT_PART_MAGIC, or not */
  uint32_t            summed;                     /* longword 1: 3..127, 128 in one test */
  uint32_t            sum;                        /* what the summed longwords add up to; 0 = valid */
  uint32_t            heads;
  uint32_t            sects;
  uint32_t            lo_cyl;
  uint32_t            hi_cyl;
  uint32_t            reserved;                   /* only printed; <= INT32_MAX */
  uint32_t            secs_per_block;             /* only printed; <= INT32_MAX */
  unsigned char       dostype[4];
};

static
void
hunt_gen_part (
hegel_testcase *            tc,
struct hunt_part *          p,
unsigned                    flags)
{
  int                 kind = (flags & HUNT_GEN_ONLY_VALID) ? 0 : hegel_draw_int (tc, 0, 5);
  int                 i;

  p->id     = HUNT_PART_MAGIC;
  p->sum    = 0;
  p->summed = hegel_draw_bool (tc) ? 64 : (uint32_t) hegel_draw_int (tc, 3, 127);
  if (kind == 4) {                                /* not a PartitionBlock */
    p->id = (uint32_t) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
    if ((p->id == HUNT_PART_MAGIC) || (p->id == HUNT_RDB_MAGIC))
      p->id = 0;
  }
  if (kind == 5)                                  /* a PartitionBlock with a wrong checksum */
    p->sum = (uint32_t) hegel_draw_u64 (tc, 1, 0xFFFFFFFFu);

  if (flags & HUNT_GEN_EDGE) {
    p->heads  = hunt_draw_u32_edge (tc);
    p->sects  = hunt_draw_u32_edge (tc);
    p->lo_cyl = hunt_draw_u32_edge (tc);
    switch (hegel_draw_int (tc, 0, 2)) {
      case 0 :                                    /* a few cylinders from lo_cyl */
        {
          uint64_t            hi = (uint64_t) p->lo_cyl + (uint64_t) hegel_draw_int (tc, 0, 8);

          p->hi_cyl = (hi > 0xFFFFFFFFu) ? 0xFFFFFFFFu : (uint32_t) hi;
        }
        break;
      case 1 :                                    /* one below lo_cyl: no cylinder at all */
        p->hi_cyl = (p->lo_cyl > 0) ? p->lo_cyl - 1 : 0;
        break;
      default :
        p->hi_cyl = hunt_draw_u32_edge (tc);
        break;
    }
  }
  else {
    p->heads  = (uint32_t) hegel_draw_int (tc, 0, 16);
    p->sects  = (uint32_t) hegel_draw_int (tc, 0, 63);
    p->lo_cyl = (uint32_t) hegel_draw_int (tc, 0, 100);
    p->hi_cyl = (uint32_t) hegel_draw_int (tc, 0, 200);
  }
  p->reserved       = (uint32_t) hegel_draw_int (tc, 0, INT_MAX);
  p->secs_per_block = (uint32_t) hegel_draw_int (tc, 0, INT_MAX);
  for (i = 0; i < 3; i ++)
    p->dostype[i] = (unsigned char) hegel_draw_int (tc, 0x21, 0x7E);
  p->dostype[3] = (unsigned char) (hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, 0x1F)
                                                         : hegel_draw_int (tc, 0x20, 0x7E));
}

static
void
hunt_write_part (
unsigned char *             sec,
const struct hunt_part *    p,
uint32_t                    next)
{
  memset (sec, 0, SECTOR_SIZE);
  hunt_put_long (sec, HUNT_L_ID, p->id);
  hunt_put_long (sec, HUNT_L_SUMMED, p->summed);
  hunt_put_long (sec, HUNT_PART_L_NEXT, next);
  hunt_put_long (sec, HUNT_PART_L_ENV, 16);       /* de_TableSize */
  hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_SURFACES, p->heads);
  hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_SECSPERBLOCK, p->secs_per_block);
  hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_BLKSPERTRACK, p->sects);
  hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_RESERVED, p->reserved);
  hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_LOWCYL, p->lo_cyl);
  hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_HIGHCYL, p->hi_cyl);
  memcpy (sec + 4 * (HUNT_PART_L_ENV + HUNT_DE_DOSTYPE), p->dostype, 4);
  hunt_set_sum (sec, p->summed, p->sum);
}

#define HUNT_MAX_NODES        20
#define HUNT_MAX_CAND         48

#define HUNT_SCAN_ZERO        0                   /* an all-zero sector */
#define HUNT_SCAN_JUNK        1                   /* starts with something that is not "RDSK" */
#define HUNT_SCAN_DECOY       2                   /* "RDSK" with a checksum that is wrong, and stays
                                                     wrong with bytes 0xdc..0xdf zeroed */

/* A disk with one Rigid Disk Block and a chain of partition blocks. */
struct hunt_layout {
  const char *        disk_name;
  uint64_t            capacity;                   /* 512-byte sectors */
  uint32_t            block_bytes;                /* rdb_BlockBytes */
  uint32_t            k;                          /* 512-byte sectors per device block */
  int                 rdb_at;                     /* sector of the RDB, 0..15 */
  uint32_t            rdb_summed;
  bool                trashed;                    /* bytes 0xdc..0xdf overwritten (affs.rst) */
  uint32_t            trash;                      /* with this, != 0 */
  uint32_t            cyl_blocks;                 /* rdb_CylBlocks */
  uint32_t            part_list;                  /* rdb_PartitionList */
  uint32_t            terminator;                 /* pb_Next of the last node: 0 or >= 2^31 */
  struct {
    int                 kind;                     /* HUNT_SCAN_* */
    uint32_t            first;                    /* JUNK: longword 0 */
    uint32_t            summed;                   /* DECOY */
    uint32_t            sum;                      /* DECOY: != 0 */
    uint32_t            trash;                    /* DECOY: bytes 0xdc..0xdf */
  }                   scan[HUNT_RDB_SCAN];        /* the other sectors of the scan area */
  int                 n;
  struct hunt_part    node[HUNT_MAX_NODES];
};

static const char * const hunt_disk_names[] = {
  "sda", "hdc", "loop0", "nvme0n1", "mmcblk0", "abcdefghijklmnopqrstuvwxyzabcde"   /* 31 chars */
};

/* Draw a layout: no disk is touched (see hunt_write_layout), so a test can
** adjust what was drawn before it is written. */
static
void
hunt_gen_layout (
hegel_testcase *            tc,
struct hunt_layout *        L,
int                         max_nodes,
unsigned                    flags)
{
  uint32_t            cand[HUNT_MAX_CAND];
  int                 ncand = 0;
  int                 s;
  int                 i;

  memset (L, 0, sizeof *L);
  L->disk_name = hunt_disk_names[hegel_draw_int (tc, 0, 5)];
  L->capacity  = ((flags & HUNT_GEN_SMALL) || hegel_draw_bool (tc))
                 ? hegel_draw_u64 (tc, 16, 96) : ((uint64_t) 1 << 40);

  switch (hegel_draw_int (tc, 0, (flags & HUNT_GEN_EDGE) ? 6 :
                                 (flags & HUNT_GEN_K_NONZERO) ? 4 : 5)) {
    case 0 :
    case 1 :
    case 2 :
      L->block_bytes = 512;
      break;
    case 3 :
      L->block_bytes = 512u << hegel_draw_int (tc, 1, 3);
      break;
    case 4 :                                      /* not a multiple of 512: rounds down to one sector */
      L->block_bytes = (uint32_t) hegel_draw_int (tc, 513, 1023);
      break;
    case 5 :                                      /* below one sector */
      L->block_bytes = (uint32_t) hegel_draw_int (tc, 0, 511);
      break;
    default :
      L->block_bytes = hunt_draw_u32_edge (tc);
      break;
  }
  L->k = L->block_bytes / 512;

  L->rdb_at  = hegel_draw_int (tc, 0, HUNT_RDB_SCAN - 1);
  L->trashed = hegel_draw_bool (tc);
  if (L->trashed) {
    L->rdb_summed = (uint32_t) hegel_draw_int (tc, HUNT_RDB_L_TRASHED + 1, 127);
    L->trash      = (uint32_t) hegel_draw_u64 (tc, 1, 0xFFFFFFFFu);
  }
  else
    L->rdb_summed = hegel_draw_bool (tc) ? 64 : (uint32_t) hegel_draw_int (tc, 3, 127);
  L->cyl_blocks = hunt_draw_u32_edge (tc);

  for (s = 0; s < HUNT_RDB_SCAN; s ++) {
    if (s == L->rdb_at)
      continue;
    switch (hegel_draw_int (tc, 0, 3)) {
      case 2 :
        L->scan[s].kind  = HUNT_SCAN_JUNK;
        L->scan[s].first = (uint32_t) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
        if ((L->scan[s].first == HUNT_RDB_MAGIC) || (L->scan[s].first == HUNT_PART_MAGIC))
          L->scan[s].first = 0;
        break;
      case 3 :
        L->scan[s].kind   = HUNT_SCAN_DECOY;
        L->scan[s].summed = (uint32_t) hegel_draw_int (tc, 3, 127);
        L->scan[s].sum    = (uint32_t) hegel_draw_u64 (tc, 1, 0xFFFFFFFFu);
        L->scan[s].trash  = (uint32_t) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
        /* If the checksum covers longword 55, zeroing it turns the sum into
        ** sum - trash: keep that away from 0, or the decoy becomes an RDB. */
        if (L->scan[s].trash == L->scan[s].sum)
          L->scan[s].trash = 0;
        break;
      default :
        L->scan[s].kind = HUNT_SCAN_ZERO;
        break;
    }
  }

  L->terminator = 0;
  switch (hegel_draw_int (tc, 0, 2)) {
    case 1 :
      L->terminator = 0xFFFFFFFFu;                /* the specification's end-of-list mark */
      break;
    case 2 :
      L->terminator = (uint32_t) hegel_draw_u64 (tc, 0x80000000u, 0xFFFFFFFFu);
      break;
    default :
      break;
  }

  if (L->k >= 1) {
    uint64_t            limit = (L->capacity - 1) / L->k;   /* last block whose sector exists */
    uint64_t            b;

    for (b = 1; (b <= limit) && (ncand < HUNT_MAX_CAND); b ++) {
      if (b * L->k != (uint64_t) L->rdb_at)       /* not on top of the RDB */
        cand[ncand ++] = (uint32_t) b;
    }
    if (max_nodes > HUNT_MAX_NODES)
      max_nodes = HUNT_MAX_NODES;
    L->n = hegel_draw_int (tc, 0, (ncand < max_nodes) ? ncand : max_nodes);
    for (i = 0; i < L->n; i ++) {                 /* distinct blocks: a partial shuffle */
      int                 j = hegel_draw_int (tc, i, ncand - 1);
      uint32_t            t = cand[i];

      cand[i] = cand[j];
      cand[j] = t;
      hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
      hunt_gen_part (tc, &L->node[i], flags);
      hegel_stop_span (tc, 0);
      L->node[i].block = cand[i];
    }
    L->part_list = (L->n > 0) ? L->node[0].block : L->terminator;
  }
  else                                            /* every block number is sector 0 */
    L->part_list = (uint32_t) hegel_draw_int (tc, 0, 3);
}

/* Build the disk a layout describes (replaces the harness's disk). */
static
void
hunt_write_layout (
const struct hunt_layout *  L)
{
  unsigned char *     sec;
  int                 s;
  int                 i;

  hunt_disk_new (L->capacity, L->disk_name);

  for (s = 0; s < HUNT_RDB_SCAN; s ++) {
    if ((s == L->rdb_at) || (L->scan[s].kind == HUNT_SCAN_ZERO))
      continue;
    sec = hunt_sector ((sector_t) s);
    if (L->scan[s].kind == HUNT_SCAN_JUNK)
      hunt_put_long (sec, HUNT_L_ID, L->scan[s].first);
    else {
      hunt_put_long (sec, HUNT_L_ID, HUNT_RDB_MAGIC);
      hunt_put_long (sec, HUNT_L_SUMMED, L->scan[s].summed);
      hunt_put_long (sec, HUNT_RDB_L_TRASHED, L->scan[s].trash);
      hunt_set_sum (sec, L->scan[s].summed, L->scan[s].sum);
    }
  }

  for (i = 0; i < L->n; i ++) {
    sec = hunt_sector ((sector_t) L->node[i].block * L->k);
    hunt_write_part (sec, &L->node[i], (i + 1 < L->n) ? L->node[i + 1].block : L->terminator);
  }

  sec = hunt_sector ((sector_t) L->rdb_at);
  memset (sec, 0, SECTOR_SIZE);
  hunt_put_long (sec, HUNT_L_ID, HUNT_RDB_MAGIC);
  hunt_put_long (sec, HUNT_L_SUMMED, L->rdb_summed);
  hunt_put_long (sec, HUNT_RDB_L_BLOCKBYTES, L->block_bytes);
  hunt_put_long (sec, HUNT_RDB_L_PARTLIST, L->part_list);
  hunt_put_long (sec, HUNT_RDB_L_CYLBLOCKS, L->cyl_blocks);
  hunt_set_sum (sec, L->rdb_summed, 0);
  if (L->trashed)                                 /* after the checksum: this is the damage */
    hunt_put_long (sec, HUNT_RDB_L_TRASHED, L->trash);
}

/* ---- the model ---- */

struct hunt_expect {
  int                 m;                          /* partitions the probe must report */
  uint64_t            from[HUNT_WALK_MAX];        /* in 512-byte sectors */
  uint64_t            size[HUNT_WALK_MAX];
  int                 node[HUNT_WALK_MAX];        /* which chain node each one is */
};

/* One partition, in arithmetic that cannot wrap.  A device block is k
** 512-byte sectors; a cylinder is heads * sects blocks; the partition is
** cylinders lo_cyl..hi_cyl inclusive.  amiga.c keeps a partition only if a
** cylinder, in 512-byte sectors, fits 32 bits ("bytes per cyl. overflows
** u32, skipping partition"), and a partition needs at least one sector. */
static
bool
hunt_model_part (
const struct hunt_part *    p,
uint32_t                    k,
uint64_t *                  from,
uint64_t *                  size)
{
  unsigned __int128   cyl = (unsigned __int128) p->heads * p->sects * k;
  unsigned __int128   f;
  unsigned __int128   z;

  if ((cyl == 0) || (cyl > 0xFFFFFFFFu) || (p->hi_cyl < p->lo_cyl))
    return (false);
  f = (unsigned __int128) p->lo_cyl * cyl;
  z = ((unsigned __int128) p->hi_cyl - p->lo_cyl + 1) * cyl;
  *from = (uint64_t) f;                           /* f + z = (hi_cyl + 1) * cyl < 2^64 */
  *size = (uint64_t) z;
  return (true);
}

static
void
hunt_expect_layout (
const struct hunt_layout *  L,
struct hunt_expect *        E)
{
  int                 walked = (L->n < HUNT_WALK_MAX) ? L->n : HUNT_WALK_MAX;
  int                 i;

  memset (E, 0, sizeof *E);
  for (i = 0; i < walked; i ++) {
    const struct hunt_part * p = &L->node[i];

    if ((p->id != HUNT_PART_MAGIC) || (p->sum != 0))
      continue;                                   /* not a valid PartitionBlock: no partition */
    if (hunt_model_part (p, L->k, &E->from[E->m], &E->size[E->m])) {
      E->node[E->m] = i;
      E->m ++;
    }
  }
}

/* The partition table the probe left in `state` against the model's. */
static
void
hunt_check_parts (
struct parsed_partitions *  state,
const struct hunt_layout *  L,
const struct hunt_expect *  E,
int                         m)
{
  int                 i;

  HEGEL_ASSERT (m == E->m,
                "%d partition(s) reported, the disk describes %d (chain of %d block(s), "
                "BlockBytes %u)", m, E->m, L->n, L->block_bytes);
  for (i = 0; i < E->m; i ++) {
    const struct hunt_part * p = &L->node[E->node[i]];

    HEGEL_ASSERT (((uint64_t) state->parts[i + 1].from == E->from[i]) &&
                  ((uint64_t) state->parts[i + 1].size == E->size[i]),
                  "slot %d (chain node %d: heads %u sects %u cyl %u..%u, BlockBytes %u): "
                  "start %llu size %llu, expected start %llu size %llu",
                  i + 1, E->node[i], p->heads, p->sects, p->lo_cyl, p->hi_cyl, L->block_bytes,
                  (unsigned long long) state->parts[i + 1].from,
                  (unsigned long long) state->parts[i + 1].size,
                  (unsigned long long) E->from[i], (unsigned long long) E->size[i]);
  }
}

/* One line describing a layout, for the counterexample report. */
static
void
hunt_note_layout (
hegel_testcase *            tc,
const struct hunt_layout *  L)
{
  char                buf[512];
  int                 i;

  snprintf (buf, sizeof buf,
            "disk %s: capacity %llu sectors, RDB at sector %d (SummedLongs %u%s), "
            "BlockBytes %u, CylBlocks %u, PartitionList %u, chain of %d, end mark 0x%08x",
            L->disk_name, (unsigned long long) L->capacity, L->rdb_at, L->rdb_summed,
            L->trashed ? ", bytes 0xdc..0xdf trashed" : "", L->block_bytes, L->cyl_blocks,
            L->part_list, L->n, L->terminator);
  hegel_note (tc, buf);
  for (i = 0; i < L->n; i ++) {
    const struct hunt_part * p = &L->node[i];

    snprintf (buf, sizeof buf,
              "  node %d at block %u: id 0x%08x SummedLongs %u sum %u heads %u sects %u "
              "cyl %u..%u reserved %u spb %u dostype %02x %02x %02x %02x",
              i, p->block, p->id, p->summed, p->sum, p->heads, p->sects, p->lo_cyl, p->hi_cyl,
              p->reserved, p->secs_per_block,
              p->dostype[0], p->dostype[1], p->dostype[2], p->dostype[3]);
    hegel_note (tc, buf);
  }
}

#endif /* AMIGA_HUNT_COMMON_H */
