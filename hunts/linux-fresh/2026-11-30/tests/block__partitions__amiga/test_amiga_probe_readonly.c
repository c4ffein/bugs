/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  amiga_partition() (the checksum retry,
**            lines 64-78)
** Property:  probing does not change the device: after amiga_partition()
**            returns, every sector reads back the bytes it held before.
** Contract:  read_part_sector() (block/partitions/core.c:714-730) hands the
**            probe a pointer into a folio of the whole device's page cache
**            (state->disk->part0->bd_mapping), the same folios every later
**            reader of those sectors gets: the formats tried after amiga
**            when it does not claim the disk (atari, mac, ultrix, ibm, karma,
**            sysv68; core.c:17-91 and the loop at 140-152), and buffered
**            reads of the device.  A probe is a reader.
**            Documentation/filesystems/affs.rst ("IMPORTANT NOTE") describes
**            the damaged-RDB case as "Linux will ignore this garbage and
**            recognize the RDB anyway", and leaves repairing the disk to the
**            user.
** Inputs:    the layouts of test_amiga_layout.c (at most 4 list blocks):
**            they include an RDB whose bytes 0xdc..0xdf were overwritten, and
**            sectors that start with "RDSK" but whose checksum is wrong and
**            stays wrong with those bytes ignored (the probe then moves on,
**            and may end without claiming the disk at all).
** Would catch: a probe that edits the sector it is validating instead of a
**            copy of it.
** Artifact risk: the harness writes the probe's copy of a sector back to
**            its disk at put time (common.h, folio_put), which is what a
**            store through a page-cache pointer amounts to; nothing marks the
**            folio dirty in the kernel, so the platter is not touched: the
**            difference is between the cached device contents and what they
**            were, for as long as the folio stays cached.
** Expected:  red? on v7.4-rc2, by reading: line 69,
**            "*(__be32 *)(data+0xdc) = 0;", is applied to the folio for
**            every sector that starts with "RDSK" and fails its checksum,
**            and is not undone when the retry fails too (line 77) nor when it
**            succeeds.  The retry itself is deliberate; whether leaving the
**            cached sector modified counts as a bug is a maintainer's call
**            (see the wiki entry). */
#include "common.h"

static struct hunt_sector before[HUNT_MAX_SECTORS];

static
void
test_probe_readonly (
hegel_testcase *            tc)
{
  struct hunt_layout  L;
  struct parsed_partitions * state;
  int                 nbefore;
  int                 res;
  int                 i;
  int                 off;

  hunt_gen_layout (tc, &L, 4, 0);
  hunt_write_layout (&L);
  hunt_note_layout (tc, &L);

  nbefore = hunt.nsec;
  memcpy (before, hunt.sec, sizeof before);

  state = hunt_state_new ();
  res   = amiga_partition (state);
  (void) hunt_check_always (state, res);

  /* The table only grows, in order: entry i is still sector before[i].n.  A
  ** sector missing from it reads as zeros, and is added only if the probe
  ** left something else there. */
  for (i = 0; i < hunt.nsec; i ++) {
    for (off = 0; off < SECTOR_SIZE; off ++) {
      unsigned char       was = (i < nbefore) ? before[i].data[off] : 0;

      HEGEL_ASSERT (hunt.sec[i].data[off] == was,
                    "amiga_partition() returned %d and left sector %llu changed: byte 0x%x "
                    "was 0x%02x, now reads 0x%02x (bytes 0x%x..0x%x: %02x %02x %02x %02x -> "
                    "%02x %02x %02x %02x)",
                    res, (unsigned long long) hunt.sec[i].n, off, was, hunt.sec[i].data[off],
                    off & ~3, (off & ~3) + 3,
                    (i < nbefore) ? before[i].data[off & ~3] : 0,
                    (i < nbefore) ? before[i].data[(off & ~3) + 1] : 0,
                    (i < nbefore) ? before[i].data[(off & ~3) + 2] : 0,
                    (i < nbefore) ? before[i].data[(off & ~3) + 3] : 0,
                    hunt.sec[i].data[off & ~3], hunt.sec[i].data[(off & ~3) + 1],
                    hunt.sec[i].data[(off & ~3) + 2], hunt.sec[i].data[(off & ~3) + 3]);
    }
  }

  hunt_state_free (state);
}

int
main (void)
{
  hegel_run_test_n (test_probe_readonly, 1000);
  return (0);
}
