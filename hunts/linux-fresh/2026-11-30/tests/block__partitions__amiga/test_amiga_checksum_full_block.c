/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  checksum_block() and its two callers
**            (lines 64, 70-71 and 106: "be32_to_cpu(..SummedLongs) & 0x7F")
** Property:  a PartitionBlock is used only if the longwords its SummedLongs
**            field says are checksummed add up to zero, also when that field
**            is 128, i.e. the checksum covers the whole 512-byte block.  Such
**            a block with a correct checksum yields its partition; with a
**            wrong one it yields none.
** Contract:  the format's checksum rule, which amiga.c applies to both block
**            types (lines 64 and 106 compare checksum_block() with 0) and
**            include/uapi/linux/affs_hardblocks.h names (rdb_SummedLongs,
**            pb_SummedLongs, pb_ChkSum).  A 512-byte block holds 128
**            longwords, so 128 is the largest count a block can declare; the
**            usual value for RDSK and PART blocks is 64.
** Inputs:    on-disk, untrusted.  The layouts of test_amiga_layout.c with at
**            most 4 list blocks, about half of which get SummedLongs = 128;
**            a block's checksum is correct, or off by a drawn non-zero
**            amount, over exactly the longwords it declares.
** Would catch: a mask where a bound was meant: 128 & 0x7F is 0, and a sum
**            over no longword is 0, which reads as "checksum correct".
** Artifact risk: none from the shims.  The generator never declares more
**            than 128 longwords (a count that does not fit the block has no
**            defined meaning) nor fewer than 3 (the checksum longword itself
**            would not be covered).
** Expected:  red? on v7.4-rc2, by reading: with SummedLongs = 128 both call
**            sites sum zero longwords, so a PART block with a wrong checksum
**            is accepted and its partition registered (the same holds for a
**            sector tagged "RDSK", and for SummedLongs = 0).  Real disks
**            declare 64, so this needs a damaged or hand-made block; low to
**            medium confidence that it is worth a patch. */
#include "common.h"

static
void
test_checksum_full_block (
hegel_testcase *            tc)
{
  struct hunt_layout  L;
  struct hunt_expect  E;
  struct parsed_partitions * state;
  int                 full = 0;                   /* list blocks declaring 128 longwords */
  int                 full_bad = 0;               /* ... whose 128 longwords do not add up to 0 */
  int                 res;
  int                 m;
  int                 i;

  hunt_gen_layout (tc, &L, 4, 0);
  for (i = 0; i < L.n; i ++) {
    if (hegel_draw_bool (tc)) {
      L.node[i].summed = 128;
      full ++;
      if (L.node[i].sum != 0)
        full_bad ++;
    }
  }
  hunt_write_layout (&L);
  hunt_expect_layout (&L, &E);
  hunt_note_layout (tc, &L);

  state = hunt_state_new ();
  res   = amiga_partition (state);
  m     = hunt_check_always (state, res);

  HEGEL_ASSERT (m == E.m,
                "%d partition(s) reported; %d of the list's %d block(s) are PART blocks whose "
                "declared longwords add up to 0 and describe a partition (%d block(s) declare "
                "SummedLongs = 128, %d of them with a wrong checksum)",
                m, E.m, L.n, full, full_bad);
  hunt_check_parts (state, &L, &E, m);
  HEGEL_ASSERT (res == ((E.m > 0) ? 1 : 0),
                "amiga_partition() returned %d for a readable RDB describing %d partition(s)",
                res, E.m);

  hunt_state_free (state);
}

int
main (void)
{
  hegel_run_test_n (test_checksum_full_block, 2000);
  return (0);
}
