/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_divrem()
** Property:  called the way every in-tree caller calls it — quotient stored
**            in the high part of the dividend, mpihelp_divrem (np + dsize,
**            0, np, nsize, dp, dsize) on a block of exactly nsize limbs —
**            it leaves R in np[0 .. dsize-1] and Q in np[dsize .. nsize-1]
**            and returns Q's top limb, with (ret * B^(nsize-dsize) + Q) * D
**            + R == N, R < D and ret in {0, 1}; D is left as it was
** Contract:  mpih-div.c:171-186: "write the NSIZE-DSIZE least significant
**            quotient limbs at QP and the DSIZE long remainder at NP ...
**            Return the most significant limb of the quotient, this is
**            always 0 or 1", and precondition 2: "it's possible to put the
**            quotient in the high part of NUM, right after the remainder in
**            NUM".  Callers: lib/crypto/mpi/mpi-pow.c:92, 206, 231, 272
**            (mpi_powm reduces the base and every square and product this
**            way, then uses np[0 .. msize-1] as the residue) and
**            mpi-div.c:144 + 197 (mpi_tdiv_r: qp = rp + dsize).  There the
**            block can be exactly nsize limbs long: rem is resized to
**            nsize + 1 limbs (mpi-div.c:80-81) and the shifted numerator
**            may use all of them (mpi-div.c:171-173).
** Inputs:    dsize 1..5 or 1..66 (1, 2 and >= 3 are separate code paths);
**            D any limbs with the top bit of its top limb set (precondition
**            1; both callers shift the divisor to get there); nsize = dsize
**            + 0..66 (preconditions 0 and 3); N in one of three shapes, see
**            gen_dividend() in common.h: any limbs / a run that makes the
**            running remainder's top limb equal the divisor's / Q0*D + R0
**            with R0 in {0, D-1, any < D}.
** Would catch: a quotient limb stored over a dividend limb the next step
**            still reads; a quotient estimate left one too large (missing
**            add-back after mpihelp_submul_1, mpih-div.c:353-358; the
**            q_test loop of the two-limb case, mpih-div.c:277-285; the
**            n1 == d1 special case, mpih-div.c:256-270); a wrong initial
**            compare-and-subtract (mpih-div.c:305-312); a write past
**            np[nsize-1] or a read below np[0] (ASan); a wrong carry in the
**            generic umul_ppmm / __udiv_qrnnd_c of longlong.h.
** Artifact risk: none known.  The oracle is a multiplication, not a second
**            division: Q*D + R is recomputed with schoolbook __int128
**            arithmetic and compared with the saved N limb for limb; with
**            R < D that determines Q and R uniquely.  dsize == 0 is never
**            passed (mpih-div.c:198-202: callers must not). */
#include "common.h"

static
void
prop_divrem_overlap (
hegel_testcase *    tc)
{
  int                 dsize = draw_size (tc, 1);
  int                 qn = draw_size (tc, 0);
  int                 nsize = dsize + qn;
  mpi_limb_t *        d_model = hegel_alloc (tc, (size_t) dsize * sizeof (mpi_limb_t));
  mpi_limb_t *        n_model = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        dp;
  mpi_limb_t *        np;
  mpi_limb_t          msq;

  gen_divisor (tc, d_model, dsize);
  gen_dividend (tc, n_model, nsize, d_model, dsize);

  note_limbs (tc, "D", d_model, dsize);
  note_limbs (tc, "N", n_model, nsize);

  dp = limbs_dup (d_model, dsize);
  np = limbs_dup (n_model, nsize);            /* exactly nsize limbs: remainder + quotient */

  msq = mpihelp_divrem (np + dsize, 0, np, nsize, dp, dsize);

  check_divrem (tc, n_model, nsize, d_model, dsize, np + dsize, 0, msq, np);
  HEGEL_ASSERT (memcmp (dp, d_model, (size_t) dsize * sizeof (mpi_limb_t)) == 0,
                "mpihelp_divrem modified its divisor (nsize=%d dsize=%d)", nsize, dsize);
  free (np);
  free (dp);
}

int
main (void)
{
  printf ("mpihelp_divrem, quotient in the high part of the dividend...\n");
  hegel_run_test_n (prop_divrem_overlap, 2000);
  printf ("PASSED\n");
  return (0);
}
