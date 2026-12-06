/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_divmod_1()
** Property:  for every N of 0..66 limbs and every non-zero limb d,
**            mpihelp_divmod_1 (Q, N, nsize, d) returns N mod d and writes
**            exactly nsize limbs at Q, equal to floor (N / d), top limb
**            included even when it is zero; N is left as it was
** Contract:  mpih-div.c:369-376 ("Write DIVIDEND_SIZE limbs of quotient at
**            QUOT_PTR.  Return the single-limb remainder.  There are no
**            constraints on the value of the divisor.").  Its call site
**            lib/crypto/mpi/mpi-div.c:118-120 (mpi_tdiv_qr, dsize == 1) reads
**            qp[qsize - 1] with qsize == nsize straight after the call to
**            trim the quotient, so the top limb must have been written, and
**            passes den's limb without normalizing it.
** Inputs:    d: any non-zero limb, edges on purpose.  nsize 0..5 or 0..66.
**            N: any limbs, or Q0*d + r0 with r0 in {0, d-1, any < d}.  Q is
**            a separate heap block of exactly nsize limbs, pre-filled with
**            0xa5 bytes so a limb left unwritten cannot pass as a zero.
** Would catch: quotient limbs stored one position off in the normalizing
**            path (quot_ptr[i + 1] / quot_ptr[0], mpih-div.c:486-496); the
**            top quotient limb left unwritten when the top dividend limb is
**            below d (mpih-div.c:506-509); a wrong correction step in the
**            generic __udiv_qrnnd_c; a write past Q's nsize limbs (ASan).
** Artifact risk: d == 0 is never drawn.  The model divides limb by limb in
**            unsigned __int128 (the compiler's 128-by-64 division): another
**            method than the kernel's half-limb __udiv_qrnnd_c.  See
**            test_divmod_1_inplace.c for Q == N.  Reach: in v7.4-rc2 the
**            only caller of mpi_tdiv_qr is mpi_tdiv_r (mpi-div.c:58), which
**            passes quot == NULL, so no in-tree path calls mpihelp_divmod_1
**            today; a failure here is a defect against the function's own
**            comment, in code that is built but currently unreached. */
#include "common.h"

static
void
prop_divmod_1 (
hegel_testcase *    tc)
{
  mpi_limb_t          d = draw_limb_nonzero (tc);
  int                 nsize = draw_size (tc, 0);
  mpi_limb_t *        model = hegel_alloc (tc, (size_t) (nsize + 1) * sizeof (mpi_limb_t));
  mpi_limb_t *        want_q = hegel_alloc (tc, (size_t) (nsize + 1) * sizeof (mpi_limb_t));
  mpi_limb_t *        np;
  mpi_limb_t *        qp;
  mpi_limb_t          want_r, got_r;
  char                buf[64];
  int                 i;

  gen_dividend_1 (tc, model, nsize, d);

  snprintf (buf, sizeof (buf), "d = %016lx", (unsigned long) d);
  hegel_note (tc, buf);
  note_limbs (tc, "N", model, nsize);

  np = limbs_dup (model, nsize);
  qp = limbs_exact (nsize);
  if (nsize > 0)
    memset (qp, 0xa5, (size_t) nsize * sizeof (mpi_limb_t));

  want_r = ref_divmod_1 (want_q, model, nsize, d);
  got_r = mpihelp_divmod_1 (qp, np, nsize, d);

  HEGEL_ASSERT (got_r == want_r,
                "mpihelp_divmod_1 returned %016lx, N mod d is %016lx (nsize=%d d=%016lx)",
                (unsigned long) got_r, (unsigned long) want_r, nsize, (unsigned long) d);
  for (i = nsize - 1; i >= 0; i--) {
    HEGEL_ASSERT (qp[i] == want_q[i],
                  "quotient limb %d of %d is %016lx, floor(N/d) has %016lx there (d=%016lx)",
                  i, nsize, (unsigned long) qp[i], (unsigned long) want_q[i],
                  (unsigned long) d);
  }
  HEGEL_ASSERT (nsize == 0 || memcmp (np, model, (size_t) nsize * sizeof (mpi_limb_t)) == 0,
                "mpihelp_divmod_1 modified a dividend that does not overlap the quotient "
                "(nsize=%d d=%016lx)", nsize, (unsigned long) d);
  free (qp);
  free (np);
}

int
main (void)
{
  printf ("mpihelp_divmod_1 against limb-by-limb division in __int128...\n");
  hegel_run_test_n (prop_divmod_1, 2000);
  printf ("PASSED\n");
  return (0);
}
