/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  amiga_partition() (finding the RDB,
**            walking the partition list, numbering the slots, the summary
**            line)
** Property:  on a disk built from a description (RDB somewhere in sectors
**            0..15, behind zero / junk / bad-checksum "RDSK" sectors; a linked
**            list of up to 20 partition blocks, some of them not PART blocks,
**            some with a wrong checksum, some with an empty geometry), the
**            probe reports exactly the valid partitions of the first 16 list
**            blocks, in list order, in slots 1, 2, 3, ... with no gap; returns
**            1 if there is at least one and 0 otherwise; and the line it
**            appends to pp_buf is " RDSK (<block size>)", then per partition
**            " <name><slot> (<DosType>)(res <Reserved> spb <SecPerBlock>)",
**            then "\n".
** Contract:  include/uapi/linux/affs_hardblocks.h (RDB_ALLOCATION_LIMIT 16:
**            where an RDB may be; the block layouts);
**            Documentation/filesystems/affs.rst "IMPORTANT NOTE" (an RDB whose
**            bytes 0xdc..0xdf were overwritten is still recognised);
**            amiga.c:88 (at most 16 list blocks), 104-107 (a block that is
**            not a checksummed PART block is passed over, the list goes on);
**            callers: block/partitions/core.c:141-157 (0 = not mine, try the
**            next format; >0 = print pp_buf and use parts[]), core.c:634
**            (every slot 1..limit-1 with a size becomes a partition, so slot
**            numbers are device names).
** Inputs:    on-disk, untrusted.  Capacity 16..96 sectors or 2^40; BlockBytes
**            512, 1024..4096, 513..1023 or < 512; list ends with 0,
**            0xFFFFFFFF or any value with bit 31 set; Reserved and
**            SectorsPerBlock <= INT_MAX and DosType printable (3 graphic
**            characters, then a control byte or a printable one), so the
**            expected text does not depend on how %d and %c treat other
**            values.
** Would catch: a partition skipped or reported twice, a slot number that
**            does not follow list order, a list that is not cut at 16 blocks
**            or stops at the first non-PART block, a decoy "RDSK" sector taken
**            for the RDB, the trashed-RDB fallback not taken, DosEnvVec
**            fields printed from the wrong index, a missing final newline.
** Artifact risk: "the list goes on past a block that is not a valid PART
**            block" and "16 blocks" are what amiga.c does, not what the RDB
**            format requires; a deliberate change of either would turn this
**            red without being a bug.  The expected text restates amiga.c's
**            three format strings from the DosEnvVec field names. */
#include "common.h"

static
void
expected_text (
const struct hunt_layout *  L,
const struct hunt_expect *  E,
const char *                part_name,
char *                      out,
size_t                      cap)
{
  size_t              len = 0;
  int                 i;

  len += (size_t) snprintf (out + len, cap - len, " %s: RDSK (%u)", L->disk_name, L->k * 512u);
  for (i = 0; (i < E->m) && (len < cap); i ++) {
    const struct hunt_part * p = &L->node[E->node[i]];

    len += (size_t) snprintf (out + len, cap - len, " %s%d (%c%c%c", part_name, i + 1,
                              p->dostype[0], p->dostype[1], p->dostype[2]);
    if (len >= cap)
      break;
    if (p->dostype[3] < 0x20)                     /* "DOS^A": a control byte as ^ and its letter */
      len += (size_t) snprintf (out + len, cap - len, "^%c", p->dostype[3] + 0x40);
    else
      len += (size_t) snprintf (out + len, cap - len, "%c", p->dostype[3]);
    if (len >= cap)
      break;
    len += (size_t) snprintf (out + len, cap - len, ")(res %u spb %u)",
                              p->reserved, p->secs_per_block);
  }
  if (len < cap)
    snprintf (out + len, cap - len, "\n");
}

static
void
test_layout (
hegel_testcase *            tc)
{
  static char         want[HUNT_PAGE_SIZE];
  struct hunt_layout  L;
  struct hunt_expect  E;
  struct parsed_partitions * state;
  const char *        got;
  int                 res;
  int                 m;

  hunt_gen_layout (tc, &L, HUNT_MAX_NODES, 0);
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

  expected_text (&L, &E, state->name, want, sizeof want);
  got = seq_buf_str (&state->pp_buf);
  HEGEL_ASSERT_EQ (state->pp_buf.len, strlen (want), "pp_buf is \"%s\"", got);
  HEGEL_ASSERT_STR_EQ (got, want);

  hunt_state_free (state);
}

int
main (void)
{
  hegel_run_test_n (test_layout, 2000);
  return (0);
}
