/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_divrem(), QEXTRA_LIMBS > 0
** Property:  with qextra = 1..4 fraction limbs, mpihelp_divrem (qp, qextra,
**            np, nsize, dp, dsize) divides N * B^qextra by D: it writes
**            nsize - dsize + qextra quotient limbs at qp (the qextra
**            fraction limbs lowest), leaves R in np[0 .. dsize-1] and
**            returns the top limb, with (ret * B^qn + Q) * D + R ==
**            N * B^qextra, R < D, ret in {0, 1}; it touches no limb outside
**            qp[0 .. qn-1] and np[0 .. nsize-1]
** Contract:  mpih-div.c:171-186: "If QEXTRA_LIMBS is non-zero, generate that
**            many fraction bits and append them after the other quotient
**            limbs" and precondition 3, "NSIZE >= DSIZE, even if
**            QEXTRA_LIMBS is non-zero".  The comment says "bits" where the
**            code (and GMP's mpn_divrem, which this is) produces limbs; the
**            property is the limb reading, which is what the three loops
**            implement (mpih-div.c:223-224, 251-254, 319-326).
** Inputs:    dsize 1..5 or 1..66; D normalized; nsize = dsize + 0..66; N in
**            the three shapes of gen_dividend(); qextra 1..4.  qp, np, dp:
**            heap blocks of exactly qn, nsize and dsize limbs, qp
**            pre-filled with 0xa5 bytes.
** Would catch: the fraction steps shifting the remainder window wrongly
**            (MPN_COPY_DECR + np[0] = 0, mpih-div.c:323-325, or n2 taken
**            from the wrong limb); integer and fraction quotient limbs
**            stored at swapped offsets (qp += qextra_limbs in the one-limb
**            case, mpih-div.c:218-224); an index below np[0] when the window
**            stops moving down (ASan).
** Artifact risk: REACH — no in-tree caller passes qextra != 0 (mpi-div.c:197
**            and the four calls in mpi-pow.c all pass 0), so a failure here
**            is a defect in a documented but unused mode, not something the
**            kernel can trigger today.  The "bits"/limbs reading above is
**            mine; a failure that disappears when qextra is read as a bit
**            count would be the comment's wording, not the code.  The oracle
**            is check_divrem() in common.h (multiplication, not division). */
#include "common.h"

static
void
prop_divrem_qextra (
hegel_testcase *    tc)
{
  int                 dsize = draw_size (tc, 1);
  int                 qint = draw_size (tc, 0);
  int                 qextra = hegel_draw_int (tc, 1, 4);
  int                 nsize = dsize + qint;
  int                 qn = qint + qextra;
  mpi_limb_t *        d_model = hegel_alloc (tc, (size_t) dsize * sizeof (mpi_limb_t));
  mpi_limb_t *        n_model = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        dp;
  mpi_limb_t *        np;
  mpi_limb_t *        qp;
  mpi_limb_t          msq;
  char                buf[64];

  gen_divisor (tc, d_model, dsize);
  gen_dividend (tc, n_model, nsize, d_model, dsize);

  snprintf (buf, sizeof (buf), "qextra = %d", qextra);
  hegel_note (tc, buf);
  note_limbs (tc, "D", d_model, dsize);
  note_limbs (tc, "N", n_model, nsize);

  dp = limbs_dup (d_model, dsize);
  np = limbs_dup (n_model, nsize);
  qp = limbs_exact (qn);
  memset (qp, 0xa5, (size_t) qn * sizeof (mpi_limb_t));

  msq = mpihelp_divrem (qp, qextra, np, nsize, dp, dsize);

  check_divrem (tc, n_model, nsize, d_model, dsize, qp, qextra, msq, np);
  HEGEL_ASSERT (memcmp (dp, d_model, (size_t) dsize * sizeof (mpi_limb_t)) == 0,
                "mpihelp_divrem modified its divisor (nsize=%d dsize=%d qextra=%d)",
                nsize, dsize, qextra);
  free (qp);
  free (np);
  free (dp);
}

int
main (void)
{
  printf ("mpihelp_divrem with fraction limbs (qextra > 0)...\n");
  hegel_run_test_n (prop_divrem_qextra, 2000);
  printf ("PASSED\n");
  return (0);
}
