/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    the two-limb primitives lib/crypto/mpi/mpih-div.c is written in,
**            as that file gets them on x86-64: longlong.h's generic
**            umul_ppmm, udiv_qrnnd (= __udiv_qrnnd_c), add_ssaaaa,
**            sub_ddmmss, and mpi-internal.h's UDIV_QRNND_PREINV
** Property:  each macro, invoked with the same argument aliasing mpih-div.c
**            uses, computes what its comment says, checked in 128-bit
**            arithmetic:
**              umul_ppmm (h, l, a, b)            h:l == a * b
**              udiv_qrnnd (q, r, n1, n0, d)      q*d + r == n1:n0, r < d
**              add_ssaaaa / sub_ddmmss           two-limb sum / difference
**                                                mod 2^128
**              UDIV_QRNND_PREINV (q, r, nh, nl, d, di)   same as udiv_qrnnd
**            and the inverse mpih-div.c computes for it (mpih-div.c:64-68)
**            is the documented DI
** Contract:  longlong.h:50-88, items 1, 3, 7, 8 (udiv_qrnnd: "HIGH_NUMERATOR
**            must be less than DENOMINATOR", and with
**            UDIV_NEEDS_NORMALIZATION the denominator's top bit must be
**            set); mpi-internal.h:102-107 ("DI being the largest limb not
**            larger than (2**(2*BITS_PER_MP_LIMB))/D - (2**BITS_PER_MP_LIMB)
**            ... the most significant bit of D has to be set").  Uses:
**            mpih-div.c:220, 243, 264, 272-273, 281, 288, 335-336 and, for
**            the pre-inverted form, 81, 87, 116, 430, 436, 464.
** Inputs:    a, b, n0 and the add/sub operands: any limbs, edges on purpose
**            (half-limb patterns: the generic macros work in 32-bit halves).
**            d: top bit set.  n1 (nh): 0 .. d-1, with 0, d-1 and d-2 drawn
**            on purpose.
** Would catch: a lost carry between the half-limb partial products of
**            umul_ppmm; a missing second correction in __udiv_qrnnd_c (the
**            "we didn't get carry" test); an argument evaluated after an
**            aliased output has been written; a pre-inverted division whose
**            correction steps are one short.
** Artifact risk: none known.  These are longlong.h's and mpi-internal.h's
**            macros, not mpih-div.c's own text: the test is here because
**            mpih-div.c is nothing but these macros in loops, and a red
**            division test is read much faster next to a green or red
**            primitive.  On CPUs with an assembly block in longlong.h the
**            first four are different code; UDIV_QRNND_PREINV is the same C
**            everywhere. */
#include "common.h"

/* n1 in 0 .. d-1, the precondition of both divisions. */
static
mpi_limb_t
draw_below (
hegel_testcase *    tc,
mpi_limb_t          d)
{
  int                 kind = hegel_draw_int (tc, 0, 3);

  if (kind == 1)
    return (0);
  if (kind == 2)
    return (d - 1);
  if (kind == 3)
    return (d - 2);                           /* d >= 2^63, so this is still >= 0 */
  return ((mpi_limb_t) hegel_draw_u64 (tc, 0, d - 1));
}

static
void
prop_limb_primitives (
hegel_testcase *    tc)
{
  char                buf[160];

  /* ---- umul_ppmm, as mpih-div.c:273 and :336 use it ---- */
  {
    mpi_limb_t          a = draw_limb (tc);
    mpi_limb_t          b = draw_limb (tc);
    ref_u128            want = (ref_u128) a * b;
    mpi_limb_t          hi, lo;

    umul_ppmm (hi, lo, a, b);
    HEGEL_ASSERT (hi == (mpi_limb_t) (want >> 64) && lo == (mpi_limb_t) want,
                  "umul_ppmm (%016lx, %016lx) = %016lx:%016lx, want %016lx:%016lx",
                  (unsigned long) a, (unsigned long) b, (unsigned long) hi, (unsigned long) lo,
                  (unsigned long) (want >> 64), (unsigned long) want);
  }

  /* ---- add_ssaaaa / sub_ddmmss, with the aliasing of mpih-div.c ---- */
  {
    mpi_limb_t          ah = draw_limb (tc);
    mpi_limb_t          al = draw_limb (tc);
    mpi_limb_t          bh = draw_limb (tc);
    mpi_limb_t          bl = draw_limb (tc);
    ref_u128            x = ((ref_u128) ah << 64) | al;
    ref_u128            y = ((ref_u128) bh << 64) | bl;
    ref_u128            sum = x + y;                      /* mod 2^128 */
    ref_u128            diff = x - y;                     /* mod 2^128 */
    mpi_limb_t          h, l;

    /* outputs distinct from inputs */
    add_ssaaaa (h, l, ah, al, bh, bl);
    HEGEL_ASSERT (h == (mpi_limb_t) (sum >> 64) && l == (mpi_limb_t) sum,
                  "add_ssaaaa (%016lx:%016lx + %016lx:%016lx) = %016lx:%016lx",
                  (unsigned long) ah, (unsigned long) al, (unsigned long) bh,
                  (unsigned long) bl, (unsigned long) h, (unsigned long) l);

    sub_ddmmss (h, l, ah, al, bh, bl);
    HEGEL_ASSERT (h == (mpi_limb_t) (diff >> 64) && l == (mpi_limb_t) diff,
                  "sub_ddmmss (%016lx:%016lx - %016lx:%016lx) = %016lx:%016lx",
                  (unsigned long) ah, (unsigned long) al, (unsigned long) bh,
                  (unsigned long) bl, (unsigned long) h, (unsigned long) l);

    /* outputs are the minuend, as sub_ddmmss (n1, n0, n1, n0, d1, d0) at mpih-div.c:243 */
    h = ah;
    l = al;
    sub_ddmmss (h, l, h, l, bh, bl);
    HEGEL_ASSERT (h == (mpi_limb_t) (diff >> 64) && l == (mpi_limb_t) diff,
                  "sub_ddmmss into its minuend (%016lx:%016lx - %016lx:%016lx) = %016lx:%016lx",
                  (unsigned long) ah, (unsigned long) al, (unsigned long) bh,
                  (unsigned long) bl, (unsigned long) h, (unsigned long) l);

    /* outputs are the subtrahend, as sub_ddmmss (n1, n0, r, n2, n1, n0) at mpih-div.c:288 */
    h = bh;
    l = bl;
    sub_ddmmss (h, l, ah, al, h, l);
    HEGEL_ASSERT (h == (mpi_limb_t) (diff >> 64) && l == (mpi_limb_t) diff,
                  "sub_ddmmss into its subtrahend (%016lx:%016lx - %016lx:%016lx) = "
                  "%016lx:%016lx",
                  (unsigned long) ah, (unsigned long) al, (unsigned long) bh,
                  (unsigned long) bl, (unsigned long) h, (unsigned long) l);
  }

  /* ---- the two divisions ---- */
  {
    mpi_limb_t          d = draw_limb_normalized (tc);
    mpi_limb_t          n1 = draw_below (tc, d);
    mpi_limb_t          n0 = draw_limb (tc);
    ref_u128            num = ((ref_u128) n1 << 64) | n0;
    mpi_limb_t          want_q = (mpi_limb_t) (num / d);  /* n1 < d: fits one limb */
    mpi_limb_t          want_r = (mpi_limb_t) (num % d);
    mpi_limb_t          want_di, di;
    mpi_limb_t          q, r;
    mpi_limb_t          dummy __maybe_unused;

    snprintf (buf, sizeof (buf), "division: n1 = %016lx  n0 = %016lx  d = %016lx",
              (unsigned long) n1, (unsigned long) n0, (unsigned long) d);
    hegel_note (tc, buf);

    /* outputs distinct from inputs, as mpih-div.c:272 */
    udiv_qrnnd (q, r, n1, n0, d);
    HEGEL_ASSERT (q == want_q && r == want_r,
                  "udiv_qrnnd (%016lx:%016lx / %016lx) = q %016lx r %016lx, want q %016lx r %016lx",
                  (unsigned long) n1, (unsigned long) n0, (unsigned long) d,
                  (unsigned long) q, (unsigned long) r,
                  (unsigned long) want_q, (unsigned long) want_r);

    /* the remainder output is the high numerator, as mpih-div.c:140, 165, 220 */
    r = n1;
    udiv_qrnnd (q, r, r, n0, d);
    HEGEL_ASSERT (q == want_q && r == want_r,
                  "udiv_qrnnd with r as high numerator (%016lx:%016lx / %016lx) = "
                  "q %016lx r %016lx, want q %016lx r %016lx",
                  (unsigned long) n1, (unsigned long) n0, (unsigned long) d,
                  (unsigned long) q, (unsigned long) r,
                  (unsigned long) want_q, (unsigned long) want_r);

    /* The inverse, by its definition (mpi-internal.h:102-105): the largest
    ** limb <= 2^128 / d - 2^64, all ones if that overflows.  d has its top
    ** bit set; 2^128 / d overflows the limb range only for d == 2^63, and
    ** for every other d it equals (2^128 - 1) / d, since d does not divide
    ** 2^128. */
    if (d == LIMB_TOP_BIT)
      want_di = LIMB_MAX;
    else
      want_di = (mpi_limb_t) (~(ref_u128) 0 / d - ((ref_u128) 1 << 64));

    /* The inverse, the way mpih-div.c:64-68 computes it. */
    if (!(d << 1))
      di = ~(mpi_limb_t) 0;
    else
      udiv_qrnnd (di, dummy, -d, 0, d);
    HEGEL_ASSERT (di == want_di,
                  "inverse of %016lx computed as mpih-div.c does is %016lx, "
                  "the documented DI is %016lx",
                  (unsigned long) d, (unsigned long) di, (unsigned long) want_di);

    /* the remainder output is the high numerator, as mpih-div.c:81, 116, 430, 464 */
    r = n1;
    UDIV_QRNND_PREINV (q, r, r, n0, d, di);
    HEGEL_ASSERT (q == want_q && r == want_r,
                  "UDIV_QRNND_PREINV (%016lx:%016lx / %016lx, di %016lx) = "
                  "q %016lx r %016lx, want q %016lx r %016lx",
                  (unsigned long) n1, (unsigned long) n0, (unsigned long) d, (unsigned long) di,
                  (unsigned long) q, (unsigned long) r,
                  (unsigned long) want_q, (unsigned long) want_r);
  }
}

int
main (void)
{
  printf ("longlong.h / mpi-internal.h two-limb primitives against __int128...\n");
  hegel_run_test_n (prop_limb_primitives, 3000);
  printf ("PASSED\n");
  return (0);
}
