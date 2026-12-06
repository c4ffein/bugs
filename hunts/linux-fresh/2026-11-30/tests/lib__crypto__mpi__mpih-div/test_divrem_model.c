/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_divrem()
** Property:  with the quotient in a block of its own, mpihelp_divrem (qp, 0,
**            np, nsize, dp, dsize) writes exactly nsize - dsize limbs at qp
**            and the remainder in np[0 .. dsize-1], and returns the
**            quotient's top limb, such that (ret * B^(nsize-dsize) + Q) * D
**            + R == N, R < D and ret in {0, 1}; D is left as it was
** Contract:  mpih-div.c:171-186 ("write the NSIZE-DSIZE least significant
**            quotient limbs at QP and the DSIZE long remainder at NP ...
**            Return the most significant limb of the quotient, this is
**            always 0 or 1"; precondition 2: "QP must either not overlap
**            with the input operands at all, or ...").  Call site with a
**            separate quotient: lib/crypto/mpi/mpi-div.c:133 + 197
**            (mpi_tdiv_qr with quot != NULL), which then stores the return
**            value as limb qp[qsize] (mpi-div.c:199-204).
** Inputs:    dsize 1..5 or 1..66; D with the top bit of its top limb set
**            (precondition 1); nsize = dsize + 0..66; N in the three shapes
**            of gen_dividend() (common.h).  qp: a heap block of exactly
**            nsize - dsize limbs pre-filled with 0xa5 bytes (an unwritten
**            limb cannot pass as zero; a limb too many is an ASan report);
**            np and dp: heap blocks of exactly nsize and dsize limbs.
** Would catch: a quotient estimate left one too large or corrected twice;
**            a quotient limb written at the wrong index or not at all (the
**            `continue` in the n1 == d1 case, mpih-div.c:264-267, is the one
**            path that stores qp[i] by a separate statement); the return
**            value disagreeing with the initial compare-and-subtract; a
**            remainder not fully reduced (R >= D).
** Artifact risk: none known for the property; the oracle is the
**            multiplication check of check_divrem() in common.h.  Reach: in
**            v7.4-rc2 mpi_tdiv_qr's only caller passes quot == NULL
**            (mpi-div.c:58), so every in-tree call uses the overlapping
**            layout that test_divrem_overlap.c covers; this file checks the
**            other layout the comment documents. */
#include "common.h"

static
void
prop_divrem (
hegel_testcase *    tc)
{
  int                 dsize = draw_size (tc, 1);
  int                 qn = draw_size (tc, 0);
  int                 nsize = dsize + qn;
  mpi_limb_t *        d_model = hegel_alloc (tc, (size_t) dsize * sizeof (mpi_limb_t));
  mpi_limb_t *        n_model = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        dp;
  mpi_limb_t *        np;
  mpi_limb_t *        qp;
  mpi_limb_t          msq;

  gen_divisor (tc, d_model, dsize);
  gen_dividend (tc, n_model, nsize, d_model, dsize);

  note_limbs (tc, "D", d_model, dsize);
  note_limbs (tc, "N", n_model, nsize);

  dp = limbs_dup (d_model, dsize);
  np = limbs_dup (n_model, nsize);
  qp = limbs_exact (qn);
  if (qn > 0)
    memset (qp, 0xa5, (size_t) qn * sizeof (mpi_limb_t));

  msq = mpihelp_divrem (qp, 0, np, nsize, dp, dsize);

  check_divrem (tc, n_model, nsize, d_model, dsize, qp, 0, msq, np);
  HEGEL_ASSERT (memcmp (dp, d_model, (size_t) dsize * sizeof (mpi_limb_t)) == 0,
                "mpihelp_divrem modified its divisor (nsize=%d dsize=%d)", nsize, dsize);
  free (qp);
  free (np);
  free (dp);
}

int
main (void)
{
  printf ("mpihelp_divrem, quotient in its own block...\n");
  hegel_run_test_n (prop_divrem, 2000);
  printf ("PASSED\n");
  return (0);
}
