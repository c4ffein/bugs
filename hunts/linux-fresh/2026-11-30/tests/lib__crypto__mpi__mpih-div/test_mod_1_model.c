/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/crypto/mpi/mpih-div.c  mpihelp_mod_1()
** Property:  mpihelp_mod_1 (N, nsize, d) == N mod d for every N of 0..66
**            limbs and every non-zero limb d, normalized or not; and it
**            leaves the dividend's limbs as they were
** Contract:  mpih-div.c:28-38 (returns the one-limb remainder; an empty
**            dividend gives 0).  Caller lib/crypto/mpi/mpi-div.c:123
**            (mpi_tdiv_qr, quot == NULL, dsize == 1) stores the return value
**            as the whole remainder (rp[0] = rlimb) and passes den's limb as
**            it is, without normalizing it: the function has to do the
**            normalization shift itself (mpih-div.c:122-150).  np there is
**            num->d, an input operand.
** Inputs:    d: any non-zero limb, edges drawn on purpose (1, 2, 3, 2^32-1,
**            2^32, 2^63-1, 2^63, 2^64-1, ...).  nsize 0..5 or 0..66.  N: any
**            limbs, or Q0*d + r0 with r0 in {0, d-1, any < d}.
** Would catch: a wrong initial remainder n1 >> (64 - shift) or a wrong limb
**            alignment in the normalizing loop; the top limb skipped or
**            counted twice in the already-normalized path (r >= d test,
**            mpih-div.c:158-161); a wrong correction step in longlong.h's
**            generic __udiv_qrnnd_c; a write to the dividend.
** Artifact risk: d == 0 is never drawn (count_leading_zeros(0) is 64 and the
**            function would shift by it; division by zero is the caller's to
**            exclude).  The model is Horner's rule in unsigned __int128,
**            nothing shared with the kernel's code.  shim/linux/count_zeros.h
**            stands in for the kernel's count_leading_zeros with
**            __builtin_clzl: same value for every non-zero argument. */
#include "common.h"

static
void
prop_mod_1 (
hegel_testcase *    tc)
{
  mpi_limb_t          d = draw_limb_nonzero (tc);
  int                 nsize = draw_size (tc, 0);
  mpi_limb_t *        model = hegel_alloc (tc, (size_t) (nsize + 1) * sizeof (mpi_limb_t));
  mpi_limb_t *        np;
  mpi_limb_t          want, got;
  char                buf[64];

  gen_dividend_1 (tc, model, nsize, d);

  snprintf (buf, sizeof (buf), "d = %016lx", (unsigned long) d);
  hegel_note (tc, buf);
  note_limbs (tc, "N", model, nsize);

  np = limbs_dup (model, nsize);              /* exactly nsize limbs: ASan sees an overread */
  want = ref_mod_1 (model, nsize, d);
  got = mpihelp_mod_1 (np, nsize, d);

  HEGEL_ASSERT (got == want,
                "mpihelp_mod_1 returned %016lx, N mod d is %016lx (nsize=%d d=%016lx)",
                (unsigned long) got, (unsigned long) want, nsize, (unsigned long) d);
  HEGEL_ASSERT (nsize == 0 || memcmp (np, model, (size_t) nsize * sizeof (mpi_limb_t)) == 0,
                "mpihelp_mod_1 modified its dividend (nsize=%d d=%016lx)",
                nsize, (unsigned long) d);
  free (np);
}

int
main (void)
{
  printf ("mpihelp_mod_1 against N mod d in __int128...\n");
  hegel_run_test_n (prop_mod_1, 2000);
  printf ("PASSED\n");
  return (0);
}
