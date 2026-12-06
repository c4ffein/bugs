/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  amiga_partition() (the RDB pointer
**            `rdb`, set at line 63, against put_dev_sector() at line 87)
** Property:  the probe uses a sector's bytes only between the
**            read_part_sector() that returned them and the put_dev_sector()
**            that gives the folio reference back.  Two runs:
**            (1) "stale read is visible": the harness zeroes its copy of a
**                sector at put time.  The disk's RDB says CylBlocks =
**                0xFFFFFFFF, which no heads * sectors product that fits u32
**                can exceed, so the "cylblk %u > rdb_CylBlocks %u!" warning
**                (line 128) must never be printed.  It is printed only if
**                rdb_CylBlocks is read from the sector after it was put.
**            (2) "no access after put": the harness frees its copy at put
**                time; ASan reports any later access (heap-use-after-free)
**                and the forked case dies.
** Contract:  block/partitions/check.h:27-35: Sector holds the folio
**            read_part_sector() took a reference on (read_mapping_folio(),
**            core.c:724) and put_dev_sector() is folio_put().  Once the
**            reference is dropped nothing keeps the folio from being
**            reclaimed, so the pointer read_part_sector() returned is dead.
** Inputs:    a well-formed RDB (any of sectors 0..15, CylBlocks 0xFFFFFFFF)
**            with 0..3 valid PartitionBlocks of small geometry
**            (heads 0..16, sectors 0..63); nothing malformed is needed.
** Would catch: any read or write through a sector pointer kept past its
**            put_dev_sector().
** Artifact risk: in the kernel the folio usually stays in the page cache
**            after the put, so the stale read returns the right value and
**            only decides whether a warning is printed; it goes wrong when
**            the folio is reclaimed in between (stale or foreign data in the
**            comparison and the message) and can fault where freed pages are
**            unmapped (debug_pagealloc).  The harness makes the dead pointer
**            fail every time; that is stricter than a quiet system, not a
**            different contract.
** Expected:  red on v7.4-rc2, by reading: line 87 puts the RDB sector, lines
**            127 and 130 read rdb->rdb_CylBlocks for every valid PART block.
**            Run (1) fails for the first partition with heads * sectors >= 1;
**            run (2) for the first valid PART block of any geometry. */
#include "common.h"

static
void
run_probe (
hegel_testcase *            tc,
int                         put_mode)
{
  struct hunt_layout  L;
  struct parsed_partitions * state;
  int                 res;

  hunt_gen_layout (tc, &L, 3, HUNT_GEN_ONLY_VALID);
  L.cyl_blocks = 0xFFFFFFFFu;                     /* nothing that fits u32 exceeds it */
  hunt_write_layout (&L);
  hunt.put_mode = put_mode;
  hunt_note_layout (tc, &L);

  state = hunt_state_new ();
  res   = amiga_partition (state);
  (void) hunt_check_always (state, res);

  HEGEL_ASSERT (strstr (hunt.log, "rdb_CylBlocks") == NULL,
                "the RDB on disk has CylBlocks = 4294967295, yet the probe warned: %s"
                "it compared against bytes of the RDB sector read after put_dev_sector() "
                "(amiga.c:87 puts it, amiga.c:127 reads rdb->rdb_CylBlocks)", hunt.log);

  hunt_state_free (state);
}

static
void
test_stale_read_is_visible (
hegel_testcase *            tc)
{
  run_probe (tc, HUNT_PUT_ZERO);
}

static
void
test_no_access_after_put (
hegel_testcase *            tc)
{
  run_probe (tc, HUNT_PUT_FREE);
}

int
main (void)
{
  int                 failed = 0;

  failed |= hegel_run_test_result_n (test_stale_read_is_visible, 500);
  failed |= hegel_run_test_result_n (test_no_access_after_put, 500);
  return (failed ? 1 : 0);
}
