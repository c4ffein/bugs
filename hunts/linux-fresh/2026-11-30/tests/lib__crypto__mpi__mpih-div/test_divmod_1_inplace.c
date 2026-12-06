/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_divmod_1()
** Property:  with the quotient written over the dividend (QUOT_PTR ==
**            DIVIDEND_PTR), mpihelp_divmod_1 still returns N mod d and
**            leaves floor (N / d) in the nsize limbs, for every N of 1..66
**            limbs and every non-zero limb d
** Contract:  mpih-div.c:375 ("QUOT_PTR and DIVIDEND_PTR might point to the
**            same limb").  The one call site, lib/crypto/mpi/mpi-div.c:118,
**            relies on it: mpi_tdiv_qr with quot == num and a one-limb
**            divisor passes qp == np (the "copy NP to temporary space" guard
**            at mpi-div.c:137 is only on the multi-limb path).
** Inputs:    d: any non-zero limb, edges on purpose.  nsize 1..5 or 1..66.
**            N: any limbs, or Q0*d + r0 with r0 in {0, d-1, any < d}.  One
**            heap block of exactly nsize limbs holds N, then Q.
** Would catch: a quotient limb stored before the dividend limb at the same
**            or a lower index has been read (an ordering slip in either
**            loop: the normalizing path stores quot_ptr[i + 1] while it
**            still needs dividend_ptr[i] and the saved n1); the top limb
**            handling `quot_ptr[i--] = 0` clobbering a limb still needed.
** Artifact risk: d == 0 is never drawn.  The expected quotient is computed
**            from a separate copy of N before the call, by limb-by-limb
**            division in unsigned __int128.  Reach: in v7.4-rc2 the only
**            caller of mpi_tdiv_qr is mpi_tdiv_r (mpi-div.c:58), which
**            passes quot == NULL, so no in-tree path calls mpihelp_divmod_1
**            today; a failure here is a defect against the function's own
**            comment, in code that is built but currently unreached. */
#include "common.h"

static
void
prop_divmod_1_inplace (
hegel_testcase *    tc)
{
  mpi_limb_t          d = draw_limb_nonzero (tc);
  int                 nsize = draw_size (tc, 1);
  mpi_limb_t *        model = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        want_q = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
  mpi_limb_t *        buf;
  mpi_limb_t          want_r, got_r;
  char                msg[64];
  int                 i;

  gen_dividend_1 (tc, model, nsize, d);

  snprintf (msg, sizeof (msg), "d = %016lx", (unsigned long) d);
  hegel_note (tc, msg);
  note_limbs (tc, "N", model, nsize);

  buf = limbs_dup (model, nsize);
  want_r = ref_divmod_1 (want_q, model, nsize, d);
  got_r = mpihelp_divmod_1 (buf, buf, nsize, d);

  HEGEL_ASSERT (got_r == want_r,
                "in place: mpihelp_divmod_1 returned %016lx, N mod d is %016lx "
                "(nsize=%d d=%016lx)",
                (unsigned long) got_r, (unsigned long) want_r, nsize, (unsigned long) d);
  for (i = nsize - 1; i >= 0; i--) {
    HEGEL_ASSERT (buf[i] == want_q[i],
                  "in place: quotient limb %d of %d is %016lx, floor(N/d) has %016lx there "
                  "(d=%016lx)",
                  i, nsize, (unsigned long) buf[i], (unsigned long) want_q[i],
                  (unsigned long) d);
  }
  free (buf);
}

int
main (void)
{
  printf ("mpihelp_divmod_1 with the quotient over the dividend...\n");
  hegel_run_test_n (prop_divmod_1_inplace, 2000);
  printf ("PASSED\n");
  return (0);
}
