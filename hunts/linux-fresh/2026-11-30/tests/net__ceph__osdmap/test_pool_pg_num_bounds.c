/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  decode_pool(), calc_pg_masks(), calc_bits_of(),
**            raw_pg_to_pg(), raw_pg_to_pps()
** Property:  decode_pool on a well-formed pg_pool_t with any 32-bit pg_num
**            and pgp_num either rejects the pool or leaves one whose folds
**            work: no undefined shift while computing the masks, and for
**            every raw seed raw_pg_to_pg yields a seed below pg_num.
** Contract:  osdmap.c:59 ("the foo_mask is the smallest value 2^n-1 that is
**            >= foo"); rados.h:89 ceph_stable_mod ("b <= bmask and
**            bmask=(2**n)-1"); osdmap.c:2320 WARN_ON (pgid->seed >=
**            old_pg_num), the invariant every folded pgid is assumed to
**            have.  decode_pool reads pg_num and pgp_num off the wire
**            (osdmap.c:840) and nothing validates them before
**            calc_pg_masks (osdmap.c:959).
** Inputs:    the pool encoding comes from the monitor's OSD map (on the
**            wire; libceph bounds-checks every other field of it).  pg_num
**            and pgp_num: 0, 1, 2, 2^31 - 1, 2^31, 2^31 + 1, 2^32 - 1 on
**            purpose, or any 32-bit value; pool ev 5..29.
** Would catch: `1 << calc_bits_of (pg_num - 1)` with a shift count of 32:
**            pg_num 0 (pg_num - 1 wraps to 2^32 - 1) and any pg_num above
**            2^31.  UBSan reports the shift; on x86 the mask comes out 0.
** Artifact risk: a real monitor never sends pg_num 0 or above 2^31, so this
**            is a hardening finding about a corrupted map, of the kind
**            decode_pool's other checks exist for.  1 << 31 (pg_num between
**            2^30 + 2 and 2^31) is signed overflow, defined under the
**            kernel's -fwrapv, and is not reported. */

#include "model.h"

static uint32_t gen_pg_num (hegel_testcase *tc)
{
  static const uint32_t edges[] = { 0, 1, 2, 0x7fffffffu, 0x80000000u, 0x80000001u, 0xffffffffu };

  if (hegel_draw_bool (tc))
    return edges[hegel_draw_int (tc, 0, 6)];
  return gen_u32 (tc);
}

static void prop_pool_pg_num (hegel_testcase *tc)
{
  struct m_opts             o = { 0 };
  struct m_crush           *c = hegel_alloc (tc, sizeof (*c));
  struct m_pool             mp;
  struct ceph_pg_pool_info *pi;
  struct ceph_pg            raw, folded;
  m_buf                     b;
  t_wire                    w;
  void                     *p;
  char                      note[128];
  int                       ret, k;

  /* a pool the model would generate, then the two counts under test */
  c->max_rules = 1;
  gen_pool (tc, &mp, 1, c, &o);
  mp.pg_num = gen_pg_num (tc);
  mp.pgp_num = gen_pg_num (tc);
  snprintf (note, sizeof (note), "pool ev %u: pg_num %#x pgp_num %#x", (unsigned) mp.ev, mp.pg_num,
            mp.pgp_num);
  hegel_note (tc, note);

  mb_init (&b, tc, 4096);
  enc_pool (&b, &mp);
  w = t_wire_new (b.buf, b.len);
  p = w.p;
  pi = calloc (1, sizeof (*pi));           /* __decode_pools: kzalloc_obj */
  if (pi == NULL)
    hegel_health_fail ("out of memory");
  pi->id = 1;

  ret = decode_pool (&p, w.p + w.n, pi);
  if (ret == 0) {
    HEGEL_ASSERT (pi->pg_num == mp.pg_num && pi->pgp_num == mp.pgp_num,
                  "decode_pool: pg_num %#x pgp_num %#x, encoded %#x %#x", pi->pg_num, pi->pgp_num,
                  mp.pg_num, mp.pgp_num);
    for (k = 0; k < 8; k++) {
      raw.pool = 1;
      raw.seed = k == 0 ? 0 : (k == 1 ? mp.pg_num : gen_u32 (tc));
      raw_pg_to_pg (pi, &raw, &folded);
      HEGEL_ASSERT (folded.seed < pi->pg_num,
                    "decode_pool accepted pg_num %#x (mask %#x), but raw seed %#x folds to %#x, "
                    "not below pg_num", pi->pg_num, (unsigned) pi->pg_num_mask, raw.seed,
                    folded.seed);
      (void) raw_pg_to_pps (pi, &raw);
    }
  }

  free (pi);
  t_wire_free (&w);
}

int main (void)
{
  hegel_run_test_n (prop_pool_pg_num, 1000);
  return 0;
}
