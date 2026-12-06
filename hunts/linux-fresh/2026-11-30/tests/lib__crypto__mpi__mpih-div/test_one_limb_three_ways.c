/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_mod_1(), mpihelp_divmod_1(),
**            mpihelp_divrem() with dsize == 1
** Property:  the file's three ways of dividing by one limb agree with each
**            other.  For every N of 1..66 limbs and non-zero limb d:
**            mpihelp_mod_1 (N, d) == the remainder mpihelp_divmod_1 returns;
**            and when d has its top bit set (so that it is also a valid
**            divisor for mpihelp_divrem): the remainder limb divrem leaves
**            in np[0] is the same, its nsize-1 quotient limbs equal the low
**            nsize-1 limbs divmod_1 wrote, and its return value equals
**            divmod_1's top quotient limb
** Contract:  the three comments describe the same division: mpih-div.c:28
**            (mod_1: the remainder), 369-376 (divmod_1: "Write DIVIDEND_SIZE
**            limbs of quotient ... Return the single-limb remainder"),
**            171-176 (divrem: "the NSIZE-DSIZE least significant quotient
**            limbs at QP and the DSIZE long remainder at NP ... Return the
**            most significant limb of the quotient").  The callers pick
**            between them by shape only: lib/crypto/mpi/mpi-div.c:114-129
**            uses mod_1 / divmod_1 for a one-limb den, and mpi-pow.c:92,
**            206, 231, 272 call divrem with msize == 1 for a one-limb
**            modulus — the result of a reduction must not depend on which.
** Inputs:    d: a normalized limb, or any non-zero limb (one case in two
**            each), edges on purpose.  nsize 1..5 or 1..66.  N: any limbs,
**            or Q0*d + r0 with r0 in {0, d-1, any < d}.  Every buffer is a
**            heap block of the exact documented size.
** Would catch: a defect in one of the three paths that the others do not
**            share — e.g. divrem's `n1 >= d` pre-subtraction (mpih-div.c:
**            213-216) against divmod_1's `r >= divisor_limb` top-limb test
**            (mpih-div.c:506-509) — and it does so without relying on this
**            harness's reference arithmetic at all: nothing here is compared
**            with a model.
** Artifact risk: none known.  If all three were wrong in the same way this
**            test would pass; test_mod_1_model.c, test_divmod_1_model.c and
**            test_divrem_model.c compare each with an independent model.
**            d == 0 is never drawn; divrem is only called with the top bit
**            of d set (its precondition 1). */
#include "common.h"

static
void
prop_one_limb_three_ways (
hegel_testcase *    tc)
{
  bool                normalized = hegel_draw_bool (tc);
  mpi_limb_t          d = normalized ? draw_limb_normalized (tc) : draw_limb_nonzero (tc);
  int                 nsize = draw_size (tc, 1);
  mpi_limb_t *        model = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        np_mod;
  mpi_limb_t *        np_dm;
  mpi_limb_t *        q_dm;
  mpi_limb_t          r_mod, r_dm;
  char                buf[64];
  int                 i;

  gen_dividend_1 (tc, model, nsize, d);

  snprintf (buf, sizeof (buf), "d = %016lx", (unsigned long) d);
  hegel_note (tc, buf);
  note_limbs (tc, "N", model, nsize);

  np_mod = limbs_dup (model, nsize);
  r_mod = mpihelp_mod_1 (np_mod, nsize, d);

  np_dm = limbs_dup (model, nsize);
  q_dm = limbs_exact (nsize);
  memset (q_dm, 0xa5, (size_t) nsize * sizeof (mpi_limb_t));
  r_dm = mpihelp_divmod_1 (q_dm, np_dm, nsize, d);

  HEGEL_ASSERT (r_mod == r_dm,
                "remainders differ: mpihelp_mod_1 %016lx, mpihelp_divmod_1 %016lx "
                "(nsize=%d d=%016lx)",
                (unsigned long) r_mod, (unsigned long) r_dm, nsize, (unsigned long) d);

  if (d & LIMB_TOP_BIT) {
    mpi_limb_t *        np_dr = limbs_dup (model, nsize);
    mpi_limb_t *        dp = limbs_dup (&d, 1);
    mpi_limb_t *        q_dr = limbs_exact (nsize - 1);
    mpi_limb_t          msq;

    if (nsize > 1)
      memset (q_dr, 0x5a, (size_t) (nsize - 1) * sizeof (mpi_limb_t));

    msq = mpihelp_divrem (q_dr, 0, np_dr, nsize, dp, 1);

    HEGEL_ASSERT (np_dr[0] == r_dm,
                  "remainders differ: mpihelp_divrem %016lx, mpihelp_divmod_1 %016lx "
                  "(nsize=%d d=%016lx)",
                  (unsigned long) np_dr[0], (unsigned long) r_dm, nsize, (unsigned long) d);
    HEGEL_ASSERT (msq == q_dm[nsize - 1],
                  "top quotient limb differs: mpihelp_divrem returned %lu, "
                  "mpihelp_divmod_1 wrote %016lx (nsize=%d d=%016lx)",
                  (unsigned long) msq, (unsigned long) q_dm[nsize - 1], nsize,
                  (unsigned long) d);
    for (i = nsize - 2; i >= 0; i--) {
      HEGEL_ASSERT (q_dr[i] == q_dm[i],
                    "quotient limb %d differs: mpihelp_divrem %016lx, mpihelp_divmod_1 %016lx "
                    "(nsize=%d d=%016lx)",
                    i, (unsigned long) q_dr[i], (unsigned long) q_dm[i], nsize,
                    (unsigned long) d);
    }
    free (q_dr);
    free (dp);
    free (np_dr);
  }

  free (q_dm);
  free (np_dm);
  free (np_mod);
}

int
main (void)
{
  printf ("mpihelp_mod_1 / mpihelp_divmod_1 / mpihelp_divrem (dsize 1) agree...\n");
  hegel_run_test_n (prop_one_limb_three_ways, 2000);
  printf ("PASSED\n");
  return (0);
}
