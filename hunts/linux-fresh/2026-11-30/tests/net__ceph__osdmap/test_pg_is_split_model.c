/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  ceph_pg_is_split(), calc_pg_masks(), raw_pg_to_pg()
** Property:  (1) ceph_pg_is_split (pgid, old, new) is true exactly when some
**            raw seed s in [old, new) — a PG that exists with new PGs and did
**            not with old — folded onto pgid->seed while the pool had old
**            PGs: raw_pg_to_pg (pool with pg_num = old, s) == pgid->seed.
**            (2) raw_pg_to_pg never returns a seed >= pg_num, and is the
**            identity below pg_num.
** Contract:  osdmap.c:2313 ceph_pg_is_split (WARN_ON (pgid->seed >=
**            old_pg_num): a pgid is always a folded seed); rados.h:89
**            ceph_stable_mod ("a stable mapping as b increases"); caller
**            net/ceph/osd_client.c:1674 calc_target, which resends a request
**            when its PG split, and :1639 which folds with the old pg_num.
** Inputs:    old in 1..2^29 (powers of two and their neighbours on purpose),
**            new in 0..old + 8192, seed in 0..old - 1 (old - 1 on purpose).
**            old = 0 is outside the contract (the WARN_ON would fire for any
**            seed; calc_target guards the call with `if (t->pg_num)`).
** Would catch: an off-by-one in old_bits / old_mask for a power-of-two
**            pg_num; a loop that stops before the last child or skips the
**            first; a mask one bit short in calc_pg_masks.
** Artifact risk: none known.  The model is a walk over [old, new) with the
**            kernel's own fold; ceph_pg_is_split never calls raw_pg_to_pg and
**            derives its mask differently (calc_bits_of (old), not old - 1). */

#include "common.h"

static const uint32_t edges[] = {
  1, 2, 3, 4, 5, 6, 7, 8, 9, 15, 16, 17, 31, 32, 33, 255, 256, 257, 1023, 1024, 1025,
  65535, 65536, 65537, (1u << 20) - 1, 1u << 20, (1u << 20) + 1, (1u << 29) - 1, 1u << 29
};
#define N_EDGES ((int) (sizeof (edges) / sizeof (edges[0])))

static void prop_pg_is_split (hegel_testcase *tc)
{
  struct ceph_pg_pool_info pi;
  struct ceph_pg           pgid, raw, folded;
  uint32_t                 old_n, new_n, s;
  bool                     expected = false, got;
  char                     note[160];
  int                      k;

  old_n = hegel_draw_bool (tc) ? edges[hegel_draw_int (tc, 0, N_EDGES - 1)]
                               : (uint32_t) hegel_draw_int (tc, 1, 5000);
  if (hegel_draw_int (tc, 0, 4) == 0)
    new_n = (uint32_t) hegel_draw_u64 (tc, 0, old_n);          /* no growth: never a split */
  else
    new_n = old_n + (uint32_t) hegel_draw_int (tc, 1, 8192);
  pgid.pool = 1;
  pgid.seed = hegel_draw_bool (tc) ? old_n - 1 : (uint32_t) hegel_draw_u64 (tc, 0, old_n - 1);

  snprintf (note, sizeof (note), "old_pg_num %u new_pg_num %u seed %u", old_n, new_n, pgid.seed);
  hegel_note (tc, note);

  memset (&pi, 0, sizeof (pi));
  pi.id = 1;
  pi.type = CEPH_POOL_TYPE_REP;
  pi.pg_num = old_n;
  pi.pgp_num = old_n;
  calc_pg_masks (&pi);

  /* (2) the fold itself */
  for (k = 0; k < 8; k++) {
    raw.pool = 1;
    raw.seed = k == 0 ? old_n - 1 : (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
    raw_pg_to_pg (&pi, &raw, &folded);
    HEGEL_ASSERT (folded.seed < old_n, "raw seed %#x folds to %u, not below pg_num %u (mask %#x)",
                  raw.seed, folded.seed, old_n, (unsigned) pi.pg_num_mask);
    if (raw.seed < old_n)
      HEGEL_ASSERT (folded.seed == raw.seed, "seed %u below pg_num %u folds to %u", raw.seed, old_n,
                    folded.seed);
  }

  /* (1) which PGs of the grown pool were part of pgid before? */
  for (s = old_n; s < new_n; s++) {
    raw.pool = 1;
    raw.seed = s;
    raw_pg_to_pg (&pi, &raw, &folded);
    if (folded.seed == pgid.seed) {
      expected = true;
      break;
    }
  }
  got = ceph_pg_is_split (&pgid, old_n, new_n);
  HEGEL_ASSERT (got == expected,
                "ceph_pg_is_split (seed %u, old %u, new %u) = %d, but %s PG in [%u, %u) folds onto "
                "seed %u with %u PGs", pgid.seed, old_n, new_n, (int) got,
                expected ? "a" : "no", old_n, new_n, pgid.seed, old_n);
}

int main (void)
{
  hegel_run_test_n (prop_pg_is_split, 3000);
  return 0;
}
