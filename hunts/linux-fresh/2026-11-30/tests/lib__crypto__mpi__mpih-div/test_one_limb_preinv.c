/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_mod_1(), mpihelp_divmod_1():
**            the pre-inverted-divisor branches (mpih-div.c:48-120, 398-468)
**            and the UDIV_QRNND_PREINV macro they use (mpi-internal.h:
**            102-131)
** Property:  built the way a CPU with a slow divide builds it (UDIV_TIME >
**            2 * UMUL_TIME + 6), the two functions still compute N mod d and
**            floor (N / d): for every N of 2..66 limbs and non-zero limb d,
**            mpihelp_mod_1 == N mod d; mpihelp_divmod_1 returns N mod d and
**            writes the nsize limbs of floor (N / d), into a separate block
**            and over the dividend alike
** Contract:  the same comments as the plain branches (mpih-div.c:28-38,
**            369-376): which branch runs is a per-CPU speed choice
**            (mpih-div.c:40-49), not a change of result.  Callers as in
**            test_mod_1_model.c / test_divmod_1_model.c.
** Inputs:    UMUL_TIME 20 / UDIV_TIME 140, the values of longlong.h's MIPS64
**            block (longlong.h:681-682): the branch condition (140 - 46) *
**            nsize > 140 then holds from nsize == 2 on, so nsize is 2..5 or
**            2..66.  d: any non-zero limb, edges on purpose (2^63 is the
**            "DIVISOR_LIMB == 100...000" special case of the inverse,
**            mpih-div.c:64-65, 100-101).  N: any limbs, or Q0*d + r0 with r0
**            in {0, d-1, any < d}.
** Would catch: a wrong inverse (mpih-div.c:64-68: -d, 0 divided by d); the
**            estimate-and-correct steps of UDIV_QRNND_PREINV being one short
**            for some (nh, nl, d), which leaves r >= d or q too small; the
**            limb alignment of the normalizing loop; the 2^63 special case.
** Artifact risk: CONFIGURATION — an x86-64 kernel never runs these branches
**            (UMUL_TIME == UDIV_TIME == 1 there), so a failure here is a bug
**            for the CPUs whose longlong.h block makes the condition true
**            (with 64-bit limbs: MIPS64, Alpha), reproduced on x86-64 with
**            the generic C umul_ppmm instead of that CPU's multiply; the C
**            of the branch and of the macro is the same on every CPU.  The
**            _Static_assert below fails the build if the override did not
**            take.  d == 0 is never drawn.  Models: __int128, as in the
**            other one-limb tests. */

/* Before common.h: mpih-div.c only defaults these when they are undefined. */
#define UMUL_TIME 20
#define UDIV_TIME 140

#include "common.h"

_Static_assert (UDIV_TIME > (2 * UMUL_TIME + 6) && (UDIV_TIME - (2 * UMUL_TIME + 6)) * 2 > UDIV_TIME,
                "the pre-inverted branches of mpih-div.c must be the ones that run from nsize 2");

static
void
prop_one_limb_preinv (
hegel_testcase *    tc)
{
  mpi_limb_t          d = draw_limb_nonzero (tc);
  int                 nsize = draw_size (tc, 2);
  mpi_limb_t *        model = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        want_q = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        np;
  mpi_limb_t *        qp;
  mpi_limb_t          want_r, got;
  char                buf[64];
  int                 i;

  gen_dividend_1 (tc, model, nsize, d);

  snprintf (buf, sizeof (buf), "d = %016lx", (unsigned long) d);
  hegel_note (tc, buf);
  note_limbs (tc, "N", model, nsize);

  want_r = ref_divmod_1 (want_q, model, nsize, d);

  /* mpihelp_mod_1 */
  np = limbs_dup (model, nsize);
  got = mpihelp_mod_1 (np, nsize, d);
  HEGEL_ASSERT (got == want_r,
                "preinv: mpihelp_mod_1 returned %016lx, N mod d is %016lx (nsize=%d d=%016lx)",
                (unsigned long) got, (unsigned long) want_r, nsize, (unsigned long) d);
  free (np);

  /* mpihelp_divmod_1, quotient in its own block */
  np = limbs_dup (model, nsize);
  qp = limbs_exact (nsize);
  memset (qp, 0xa5, (size_t) nsize * sizeof (mpi_limb_t));
  got = mpihelp_divmod_1 (qp, np, nsize, d);
  HEGEL_ASSERT (got == want_r,
                "preinv: mpihelp_divmod_1 returned %016lx, N mod d is %016lx "
                "(nsize=%d d=%016lx)",
                (unsigned long) got, (unsigned long) want_r, nsize, (unsigned long) d);
  for (i = nsize - 1; i >= 0; i--) {
    HEGEL_ASSERT (qp[i] == want_q[i],
                  "preinv: quotient limb %d of %d is %016lx, floor(N/d) has %016lx there "
                  "(d=%016lx)",
                  i, nsize, (unsigned long) qp[i], (unsigned long) want_q[i],
                  (unsigned long) d);
  }
  free (qp);
  free (np);

  /* mpihelp_divmod_1, quotient over the dividend (mpih-div.c:375) */
  np = limbs_dup (model, nsize);
  got = mpihelp_divmod_1 (np, np, nsize, d);
  HEGEL_ASSERT (got == want_r,
                "preinv, in place: mpihelp_divmod_1 returned %016lx, N mod d is %016lx "
                "(nsize=%d d=%016lx)",
                (unsigned long) got, (unsigned long) want_r, nsize, (unsigned long) d);
  for (i = nsize - 1; i >= 0; i--) {
    HEGEL_ASSERT (np[i] == want_q[i],
                  "preinv, in place: quotient limb %d of %d is %016lx, floor(N/d) has %016lx "
                  "there (d=%016lx)",
                  i, nsize, (unsigned long) np[i], (unsigned long) want_q[i],
                  (unsigned long) d);
  }
  free (np);
}

int
main (void)
{
  printf ("mpihelp_mod_1 / mpihelp_divmod_1, pre-inverted divisor branches...\n");
  hegel_run_test_n (prop_one_limb_preinv, 2000);
  printf ("PASSED\n");
  return (0);
}
