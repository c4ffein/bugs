/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  amiga_partition(), checksum_block()
** Property:  whatever the disk holds, the probe (a) touches only the 512
**            bytes of sectors it asked for, while it holds them (ASan: each
**            read is its own exact-size heap block) and raises no UBSan
**            report; (b) terminates after at most 32 sector reads (16 for the
**            RDB scan, 16 partition blocks), list cycles included;
**            (c) returns -1, 0 or 1, with -1 exactly when it asked for a
**            sector past the end of the disk (no I/O error is injected here);
**            (d) balances read_part_sector() / put_dev_sector(); (e) fills
**            partition slots only in order from 1, at most 16, each with a
**            non-zero size and start + size not wrapping sector_t, and none
**            when it returns 0; (f) keeps pp_buf within its page and, when it
**            returns 1, ends the summary with a newline.
** Contract:  the input is the first sectors of any block device the kernel
**            scans for partitions (a removable disk, a loop or nbd image):
**            untrusted bytes.  block/partitions/core.c:119-176 is the caller:
**            it relies on the return convention, on parts[] holding only
**            what the winning probe put there (it adds every slot with a
**            size, core.c:634), and prints pp_buf as one string.
**            amiga.c:109-114 promises the overflow checks; check.h:31-35 the
**            reference pairing.
** Inputs:    capacity 1..15 sectors (shorter than the RDB scan), 16..64, or
**            anything up to 2^64-1 (bdev_disk_changed() does not scan a
**            capacity of 0); up to 10 of the first 64 sectors filled with
**            arbitrary bytes and/or stamped "RDSK" / "PART" with SummedLongs,
**            BlockBytes and geometry drawn small, at the 32-bit edges or
**            anywhere, checksum made valid or left as it falls; list pointers
**            0, small, at the edges, or (2 in 5) the number of a sector filled
**            so far, the block's own included, so chains and cycles happen.
** Would catch: a checksum loop running past the sector for a large
**            SummedLongs, an unbounded walk of a cyclic partition list, a
**            reference leak or double put on a rarely taken path, a slot
**            index past the 16 an RDB can add, a wrapped start/size reaching
**            parts[], a shift or signed overflow UBSan can see.
** Artifact risk: under the default put mode a sector's bytes stay readable
**            after put_dev_sector() until the probe returns, so this test
**            does not see reads of a sector after its reference was dropped;
**            test_amiga_sector_lifetime.c is the one that looks for those. */
#include "common.h"

#define MAX_FILL 10

/* The sectors this case has filled so far (the one being filled included), so
** that a list pointer can land on a block that holds something: with
** BlockBytes 512 that is how the walk reaches a PART block, a chain, or a
** cycle (a block naming itself is read 16 times and fills 16 slots). */
static uint32_t     filled[MAX_FILL];
static int          nfilled;

/* A block number as an RDB or PART block might hold it. */
static
uint32_t
draw_block_ptr (
hegel_testcase *            tc)
{
  switch (hegel_draw_int (tc, 0, 4)) {
    case 0 :
      return (0);
    case 1 :
      return ((uint32_t) hegel_draw_int (tc, 0, 70));
    case 2 :
    case 3 :
      if (nfilled > 0)
        return (filled[hegel_draw_int (tc, 0, nfilled - 1)]);
      return ((uint32_t) hegel_draw_int (tc, 0, 70));
    default :
      return (hunt_draw_u32_edge (tc));
  }
}

static
uint32_t
draw_geometry (
hegel_testcase *            tc)
{
  return (hegel_draw_bool (tc) ? (uint32_t) hegel_draw_int (tc, 0, 64) : hunt_draw_u32_edge (tc));
}

static
void
fill_sector (
hegel_testcase *            tc,
unsigned char *             sec)
{
  int                 kind = hegel_draw_int (tc, 0, 2);   /* 0 raw, 1 "RDSK", 2 "PART" */
  uint32_t            summed;

  if (hegel_draw_bool (tc))                       /* arbitrary bytes underneath */
    hegel_draw_bytes (tc, SECTOR_SIZE, SECTOR_SIZE, sec, SECTOR_SIZE);
  if (kind == 0)
    return;

  summed = hegel_draw_bool (tc) ? 64 : hunt_draw_u32_edge (tc);
  hunt_put_long (sec, HUNT_L_SUMMED, summed);
  if (kind == 1) {
    hunt_put_long (sec, HUNT_L_ID, HUNT_RDB_MAGIC);
    switch (hegel_draw_int (tc, 0, 2)) {
      case 0 :
        hunt_put_long (sec, HUNT_RDB_L_BLOCKBYTES, 512);
        break;
      case 1 :
        hunt_put_long (sec, HUNT_RDB_L_BLOCKBYTES, (uint32_t) hegel_draw_int (tc, 0, 8192));
        break;
      default :
        hunt_put_long (sec, HUNT_RDB_L_BLOCKBYTES, hunt_draw_u32_edge (tc));
        break;
    }
    hunt_put_long (sec, HUNT_RDB_L_PARTLIST, draw_block_ptr (tc));
    hunt_put_long (sec, HUNT_RDB_L_CYLBLOCKS, hunt_draw_u32_edge (tc));
  }
  else {
    hunt_put_long (sec, HUNT_L_ID, HUNT_PART_MAGIC);
    hunt_put_long (sec, HUNT_PART_L_NEXT, draw_block_ptr (tc));
    hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_SURFACES, draw_geometry (tc));
    hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_BLKSPERTRACK, draw_geometry (tc));
    hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_LOWCYL, draw_geometry (tc));
    hunt_put_long (sec, HUNT_PART_L_ENV + HUNT_DE_HIGHCYL, draw_geometry (tc));
  }
  /* Usually make the checksum hold, over the longwords amiga.c sums (the low
  ** seven bits of SummedLongs); it can only be set if it is one of them. */
  if (((summed & 0x7F) >= 3) && (hegel_draw_int (tc, 0, 3) != 0))
    hunt_set_sum (sec, summed & 0x7F, 0);
}

static
void
test_robust (
hegel_testcase *            tc)
{
  struct parsed_partitions * state;
  uint64_t            capacity;
  uint64_t            top;
  char                buf[160];
  int                 nfill;
  int                 res;
  int                 m;
  int                 i;

  switch (hegel_draw_int (tc, 0, 2)) {
    case 0 :
      capacity = hegel_draw_u64 (tc, 1, 15);
      break;
    case 1 :
      capacity = hegel_draw_u64 (tc, 16, 64);
      break;
    default :
      capacity = hegel_draw_u64 (tc, 65, UINT64_MAX);
      break;
  }
  hunt_disk_new (capacity, "sda");

  top     = (capacity - 1 < 63) ? capacity - 1 : 63; /* highest sector this test fills */
  nfilled = 0;
  nfill   = hegel_draw_int (tc, 0, MAX_FILL);
  for (i = 0; i < nfill; i ++) {
    uint64_t            s;

    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    /* Half of them in the RDB scan area, when the disk has one. */
    s = hegel_draw_bool (tc) ? hegel_draw_u64 (tc, 0, (top < 15) ? top : 15)
                             : hegel_draw_u64 (tc, 0, top);
    filled[nfilled ++] = (uint32_t) s;
    fill_sector (tc, hunt_sector ((sector_t) s));
    hegel_stop_span (tc, 0);
  }
  snprintf (buf, sizeof buf, "capacity %llu sectors, %d sector(s) filled",
            (unsigned long long) capacity, nfill);
  hegel_note (tc, buf);

  state = hunt_state_new ();
  res   = amiga_partition (state);
  m     = hunt_check_always (state, res);

  HEGEL_ASSERT (hunt.reads <= 32,
                "%d sector reads; the RDB scan reads at most 16 and the partition walk "
                "at most 16", hunt.reads);
  HEGEL_ASSERT ((res == -1) == (state->access_beyond_eod != 0),
                "returned %d with access_beyond_eod %d: with no I/O error, -1 is for a "
                "sector past the end of the disk and nothing else",
                res, (int) state->access_beyond_eod);
  if (res == 1)
    HEGEL_ASSERT ((state->pp_buf.len > 0) &&
                  (state->pp_buf.buffer[state->pp_buf.len - 1] == '\n'),
                  "returned 1 (%d partition(s)) without ending its summary line", m);

  hunt_state_free (state);
}

int
main (void)
{
  hegel_run_test_n (test_robust, 3000);
  return (0);
}
