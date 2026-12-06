/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  amiga_partition() (the geometry
**            arithmetic, lines 116-173)
** Property:  for a well-formed Rigid Disk Block and 1..3 valid
**            PartitionBlocks, the slots filled are exactly the partitions the
**            geometry describes, computed in 128-bit arithmetic: with
**            cyl = Surfaces * BlocksPerTrack * (BlockBytes / 512), a partition
**            is kept iff 0 < cyl <= U32_MAX and HighCyl >= LowCyl, and then
**            start = LowCyl * cyl, size = (HighCyl - LowCyl + 1) * cyl
**            (512-byte sectors).  Anything else fills no slot.
** Contract:  amiga.c:109-114 ("Some careful checks are in order, so check for
**            potential overflows. We are multiplying four 32 bit numbers to
**            one sector_t!"), 133-141 (a cylinder normalised to 512-byte
**            blocks must fit u32, else the partition is skipped), 143-169;
**            the caller, block/partitions/core.c:634 + blk_add_partition(),
**            turns every slot with size != 0 into a block device and only
**            clamps it to the disk's capacity, so a wrapped start or size
**            becomes a device over the wrong sectors.
** Inputs:    on-disk, untrusted.  RDB in sector 0..15, checksum valid (or
**            valid once bytes 0xdc..0xdf are ignored, affs.rst); BlockBytes
**            512, a multiple, a non-multiple, < 512, or any u32;
**            Surfaces / BlocksPerTrack / LowCyl / HighCyl drawn around 0,
**            2^16, 2^31 and 2^32 on purpose (65535 * 65537 = 2^32 - 1 is kept,
**            65536 * 65536 is not); HighCyl also LowCyl - 1 and LowCyl + few.
** Would catch: an overflow check on the wrong operand, a 32-bit truncation
**            of start or size, a partition with HighCyl < LowCyl registered
**            with a wrapped size, heads and sectors read from the wrong
**            DosEnvVec slots, BlockBytes not applied (or applied twice).
** Artifact risk: the model keeps amiga.c's own limit (a cylinder of more
**            than U32_MAX sectors is refused); that limit is the kernel's
**            choice, stated in its comments, not the RDB format's.  The disk
**            is the harness's sparse table (common.h), capacity up to 2^40
**            sectors, so large block numbers are readable without a large
**            image. */
#include "common.h"

static
void
test_geometry (
hegel_testcase *            tc)
{
  struct hunt_layout  L;
  struct hunt_expect  E;
  struct parsed_partitions * state;
  int                 res;
  int                 m;

  hunt_gen_layout (tc, &L, 3, HUNT_GEN_EDGE | HUNT_GEN_ONLY_VALID);
  hunt_write_layout (&L);
  hunt_expect_layout (&L, &E);
  hunt_note_layout (tc, &L);

  state = hunt_state_new ();
  res   = amiga_partition (state);
  m     = hunt_check_always (state, res);

  HEGEL_ASSERT (! state->access_beyond_eod,
                "access_beyond_eod set, but every block the RDB names is inside the disk "
                "(%d reads)", hunt.reads);
  HEGEL_ASSERT (res == ((E.m > 0) ? 1 : 0),
                "amiga_partition() returned %d for a readable RDB describing %d partition(s)",
                res, E.m);
  hunt_check_parts (state, &L, &E, m);

  hunt_state_free (state);
}

int
main (void)
{
  hegel_run_test_n (test_geometry, 3000);
  return (0);
}
