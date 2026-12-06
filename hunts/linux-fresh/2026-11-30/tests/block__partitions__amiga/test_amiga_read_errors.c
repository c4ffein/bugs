/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  amiga_partition() (the two paths on
**            which read_part_sector() returns NULL, lines 54-59 and 96-101)
** Property:  (1) I/O error.  If the i-th sector read fails, the probe returns
**            -1, holds no sector reference, never puts a sector it did not
**            get, and leaves access_beyond_eod alone.  If i is past the reads
**            the probe makes, the result (return value, slots, summary line)
**            is the one of a fault-free probe of the same disk: probing is
**            repeatable.
**            (2) Beyond the end.  If the partition list of an otherwise valid
**            RDB ends in a block number past the disk's capacity, the probe
**            returns -1 with access_beyond_eod set, unless the 16-block limit
**            stops the walk before that pointer is followed.
** Contract:  block/partitions/core.c:144-151 ("We have hit an I/O error which
**            we don't report now. But record it, and let the others do their
**            job": res < 0 is how a probe says so); core.c:160-161 and
**            596-606 (access_beyond_eod turns the error into -ENOSPC and
**            makes blk_add_partitions() retry after unlocking the native
**            capacity, so it must be set for a read past the end and only
**            then); block/partitions/check.h:31-35 (one put_dev_sector() per
**            successful read_part_sector(): the folio reference).
** Inputs:    the layouts of test_amiga_layout.c; fail_at 0..40 drawn before
**            the probe runs (a probe makes at most 32 reads); for (2),
**            capacity 16..96 sectors, BlockBytes >= 512, the dangling block
**            either the first one past the end or anywhere up to 2^31 - 1.
** Would catch: a leaked folio reference on an error path, put_dev_sector()
**            run by the loop's increment on a Sector whose read failed, a
**            NULL sector pointer dereferenced, an unreadable partition block
**            swallowed (the probe answering 1 with a short table, which would
**            also defeat the native-capacity retry), an I/O error reported as
**            beyond-end-of-device.
** Artifact risk: read_part_sector() is the harness's (common.h), modelled on
**            core.c:714-730: it decides "beyond the end" before "I/O error",
**            as the kernel does.  The fault-free reference run is the code
**            under test itself, so (1)'s second half checks repeatability,
**            not correctness (test_amiga_layout.c does that). */
#include "common.h"

#define MAX_SLOTS 17                              /* slots 1..16 */

struct outcome {
  int                 res;
  int                 m;
  int                 reads;
  bool                beyond_eod;
  uint64_t            from[MAX_SLOTS];
  uint64_t            size[MAX_SLOTS];
  size_t              text_len;
  char                text[HUNT_PAGE_SIZE];
};

/* Build the disk, probe it (the fail_at-th read failing, -1 for none) and
** check what holds for every probe. */
static
void
probe (
const struct hunt_layout *  L,
int                         fail_at,
struct outcome *            o)
{
  struct parsed_partitions * state;
  int                 i;

  hunt_write_layout (L);
  hunt.fail_read_at = fail_at;
  state = hunt_state_new ();

  memset (o, 0, sizeof *o);
  o->res        = amiga_partition (state);
  o->m          = hunt_check_always (state, o->res);
  o->reads      = hunt.reads;
  o->beyond_eod = state->access_beyond_eod;
  for (i = 1; i <= o->m; i ++) {
    o->from[i] = state->parts[i].from;
    o->size[i] = state->parts[i].size;
  }
  o->text_len = state->pp_buf.len;
  memcpy (o->text, state->pp_buf.buffer, o->text_len);   /* len < size: checked above */

  hunt_state_free (state);
}

static
void
test_io_error (
hegel_testcase *            tc)
{
  static struct outcome clean;
  static struct outcome faulty;
  struct hunt_layout  L;
  int                 fail_at;
  int                 i;

  hunt_gen_layout (tc, &L, HUNT_MAX_NODES, 0);
  fail_at = hegel_draw_int (tc, 0, 40);
  hunt_note_layout (tc, &L);

  probe (&L, -1, &clean);
  HEGEL_ASSERT ((clean.res >= 0) && ! clean.beyond_eod,
                "fault-free probe of a disk whose blocks are all readable: returned %d, "
                "access_beyond_eod %d", clean.res, (int) clean.beyond_eod);

  probe (&L, fail_at, &faulty);
  if (fail_at < clean.reads) {
    HEGEL_ASSERT (faulty.res == -1,
                  "read %d of %d failed with an I/O error, amiga_partition() returned %d",
                  fail_at, clean.reads, faulty.res);
    HEGEL_ASSERT (! faulty.beyond_eod,
                  "read %d failed with an I/O error inside the disk, yet access_beyond_eod "
                  "is set", fail_at);
  }
  else {
    HEGEL_ASSERT_EQ (faulty.res, clean.res, "second probe of the same disk");
    HEGEL_ASSERT_EQ (faulty.m, clean.m, "second probe of the same disk");
    HEGEL_ASSERT_EQ (faulty.reads, clean.reads, "second probe of the same disk");
    for (i = 1; i <= clean.m; i ++) {
      HEGEL_ASSERT_EQ (faulty.from[i], clean.from[i], "slot %d, second probe", i);
      HEGEL_ASSERT_EQ (faulty.size[i], clean.size[i], "slot %d, second probe", i);
    }
    HEGEL_ASSERT_EQ (faulty.text_len, clean.text_len, "summary line, second probe");
    HEGEL_ASSERT_BYTES_EQ (faulty.text, clean.text, clean.text_len, "summary line, second probe");
  }
}

static
void
test_beyond_eod (
hegel_testcase *            tc)
{
  static struct outcome o;
  struct hunt_layout  L;
  struct hunt_expect  E;
  uint64_t            first_past;
  char                buf[160];

  hunt_gen_layout (tc, &L, HUNT_MAX_NODES, HUNT_GEN_SMALL | HUNT_GEN_K_NONZERO);
  /* The list now ends in a block whose sector does not exist.  first_past is
  ** the lowest such block: capacity <= 96 and k >= 1, so it is at most 96. */
  first_past   = (L.capacity + L.k - 1) / L.k;
  L.terminator = hegel_draw_bool (tc) ? (uint32_t) first_past
                                      : (uint32_t) hegel_draw_u64 (tc, first_past, 0x7FFFFFFFu);
  if (L.n == 0)
    L.part_list = L.terminator;
  hunt_expect_layout (&L, &E);
  hunt_note_layout (tc, &L);
  snprintf (buf, sizeof buf, "the list ends in block %u = sector %llu, capacity %llu",
            L.terminator, (unsigned long long) L.terminator * L.k,
            (unsigned long long) L.capacity);
  hegel_note (tc, buf);

  probe (&L, -1, &o);
  if (L.n < HUNT_WALK_MAX) {                      /* the walk reaches the dangling pointer */
    HEGEL_ASSERT (o.res == -1,
                  "partition list of %d block(s) ends in block %u, past the end of the disk; "
                  "amiga_partition() returned %d", L.n, L.terminator, o.res);
    HEGEL_ASSERT (o.beyond_eod,
                  "a partition block past the end of the disk was asked for and "
                  "access_beyond_eod is not set");
  }
  else {                                          /* 16 blocks read: the walk stops first */
    HEGEL_ASSERT (! o.beyond_eod, "access_beyond_eod set though the walk stops at 16 blocks");
    HEGEL_ASSERT (o.res == ((E.m > 0) ? 1 : 0),
                  "returned %d for %d partition(s) in the first 16 list blocks", o.res, E.m);
    HEGEL_ASSERT_EQ (o.m, E.m);
  }
}

int
main (void)
{
  int                 failed = 0;

  failed |= hegel_run_test_result_n (test_io_error, 2000);
  failed |= hegel_run_test_result_n (test_beyond_eod, 1000);
  return (failed ? 1 : 0);
}
