/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by every test of lib/crypto/mpi/mpih-div.c (Linux v7.4-rc2).
**
** 1. Compiles the kernel code into the test's translation unit, straight
**    from the checkout: mpih-div.c (the target) and the four siblings it
**    calls and cannot be linked without — mpih-cmp.c (mpihelp_cmp),
**    generic_mpih-add1.c (mpihelp_add_n), generic_mpih-sub1.c
**    (mpihelp_sub_n), generic_mpih-mul3.c (mpihelp_submul_1).  These are the
**    files lib/crypto/mpi/Makefile builds on every architecture.
**
** 2. Configuration.  With W_TYPE_SIZE == 64 on x86-64, longlong.h has no
**    inline-assembly block that applies (its 80x86 block is W_TYPE_SIZE == 32
**    only), so the kernel and this build both get the generic C versions:
**    umul_ppmm in 32-bit halves, udiv_qrnnd = __udiv_qrnnd_c,
**    UDIV_NEEDS_NORMALIZATION = 1.  mpih-div.c then defaults UMUL_TIME and
**    UDIV_TIME to 1, which selects the plain udiv_qrnnd branches of
**    mpihelp_mod_1 / mpihelp_divmod_1; the UDIV_QRNND_PREINV branches are
**    compiled but dead in this configuration, as they are in an x86-64
**    kernel.  They are live where longlong.h's block for the CPU sets
**    UDIV_TIME > 2 * UMUL_TIME + 6 (64-bit limbs: MIPS64, longlong.h:681-682,
**    UMUL_TIME 20 / UDIV_TIME 140).  mpih-div.c takes both macros under
**    #ifndef, so a test that defines them BEFORE including this header
**    builds those branches instead: test_one_limb_preinv.c does.
**
** 3. An independent reference for multi-limb arithmetic (the ref_ functions):
**    schoolbook loops over unsigned __int128, written for this harness.  None
**    of it shares code or method with the kernel's Knuth-D division.
**
** 4. Generators.
*/
#ifndef MPIH_DIV_COMMON_H
#define MPIH_DIV_COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "hegel_c.h"

/* tools/include/linux/module.h uses `bool` without including anything, and
** tools/include/linux/kernel.h includes <assert.h>, whose assert() macro
** mpi-internal.h then redefines with a different body.  Including both
** headers here, in this order, and dropping libc's assert before the kernel
** file sees it keeps that build quiet.  Nothing in this module uses either
** assert. */
#include <linux/types.h>
#include <linux/kernel.h>
#undef assert

/* ---- the kernel code, compiled from the checkout (-I$(KERNEL)/lib/crypto/mpi) ---- */
#include "mpih-div.c"
#include "mpih-cmp.c"
#include "generic_mpih-add1.c"
#include "generic_mpih-sub1.c"
#include "generic_mpih-mul3.c"

/* mpi-internal.h's `#define assert(x) ...` must not leak into the tests. */
#undef assert

/* mpi-internal.h's static inline RESIZE_IF_NEEDED() names mpi_resize()
** (mpiutil.c, not compiled here).  Nothing calls RESIZE_IF_NEEDED, so GCC
** emits no reference; this definition only makes the link independent of
** that.  It must never run. */
int
mpi_resize (
MPI                 a,
unsigned            nlimbs)
{
  (void) a;
  (void) nlimbs;
  abort ();
}

_Static_assert (sizeof (mpi_limb_t) == 8, "these tests are written for 64-bit limbs");
_Static_assert (BITS_PER_MPI_LIMB == 64, "these tests are written for 64-bit limbs");
_Static_assert (UDIV_NEEDS_NORMALIZATION == 1,
                "expected longlong.h's generic udiv_qrnnd (see common.h, point 2)");

typedef unsigned __int128 ref_u128;

#define LIMB_TOP_BIT  ((mpi_limb_t) 1 << 63)
#define LIMB_MAX      (~(mpi_limb_t) 0)

/* Size ranges.  Small sizes reach every branch of the division (dsize 1, 2
** and >= 3 are three separate code paths); the wide range covers what the
** callers pass for RSA: a 4096-bit modulus is 64 limbs, and mpi_powm()
** reduces products of twice that size. */
#define SIZE_SMALL  5
#define SIZE_WIDE   66

/* ====================================================================== */
/* Exact-size heap buffers: ASan sees a write one limb past the end.        */
/* ====================================================================== */

static
mpi_limb_t *
limbs_exact (
int                 n)
{
  /* n == 0 still gets a block (of one byte), so that a stray limb written
  ** through a zero-limb quotient pointer is an ASan report, not a NULL
  ** dereference with a less telling message. */
  mpi_limb_t *        p = malloc (n > 0 ? (size_t) n * sizeof (mpi_limb_t) : 1);

  if (p == NULL)
    abort ();
  return (p);
}

static
mpi_limb_t *
limbs_dup (
const mpi_limb_t *  src,
int                 n)
{
  mpi_limb_t *        p = limbs_exact (n);

  if (n > 0)
    memcpy (p, src, (size_t) n * sizeof (mpi_limb_t));
  return (p);
}

/* ====================================================================== */
/* Reference arithmetic (little-endian limb arrays, as the kernel's).       */
/* ====================================================================== */

/* out[0 .. an+bn-1] = a[0 .. an-1] * b[0 .. bn-1].  out must not overlap. */
static
void
ref_mul (
mpi_limb_t *        out,
const mpi_limb_t *  a,
int                 an,
const mpi_limb_t *  b,
int                 bn)
{
  int                 i, j;

  for (i = 0; i < an + bn; i++)
    out[i] = 0;
  for (i = 0; i < an; i++) {
    mpi_limb_t          carry = 0;

    for (j = 0; j < bn; j++) {
      /* (2^64-1)^2 + 2 * (2^64-1) == 2^128 - 1: never overflows. */
      ref_u128            t = (ref_u128) a[i] * b[j] + out[i + j] + carry;

      out[i + j] = (mpi_limb_t) t;
      carry = (mpi_limb_t) (t >> 64);
    }
    out[i + bn] = carry;
  }
}

/* acc[0 .. n-1] += b[0 .. bn-1]  (bn <= n).  Returns the carry out. */
static
mpi_limb_t
ref_add_into (
mpi_limb_t *        acc,
int                 n,
const mpi_limb_t *  b,
int                 bn)
{
  ref_u128            c = 0;
  int                 i;

  for (i = 0; i < n; i++) {
    c += acc[i];
    if (i < bn)
      c += b[i];
    acc[i] = (mpi_limb_t) c;
    c >>= 64;
  }
  return ((mpi_limb_t) c);
}

/* acc[0 .. n-1] -= b[0 .. bn-1]  (bn <= n).  Returns the borrow out. */
static
mpi_limb_t
ref_sub_from (
mpi_limb_t *        acc,
int                 n,
const mpi_limb_t *  b,
int                 bn)
{
  mpi_limb_t          borrow = 0;
  int                 i;

  for (i = 0; i < n; i++) {
    mpi_limb_t          sub = (i < bn) ? b[i] : 0;
    ref_u128            t = (ref_u128) acc[i] - sub - borrow;   /* wraps mod 2^128 */

    acc[i] = (mpi_limb_t) t;
    borrow = (mpi_limb_t) (t >> 64) & 1;
  }
  return (borrow);
}

/* Three-way comparison of two n-limb numbers. */
static
int
ref_cmp (
const mpi_limb_t *  a,
const mpi_limb_t *  b,
int                 n)
{
  int                 i;

  for (i = n - 1; i >= 0; i--) {
    if (a[i] != b[i])
      return (a[i] > b[i] ? 1 : -1);
  }
  return (0);
}

/* N mod d by Horner's rule, one 128-by-64 division per limb.  d != 0. */
static
mpi_limb_t
ref_mod_1 (
const mpi_limb_t *  n,
int                 nsize,
mpi_limb_t          d)
{
  ref_u128            r = 0;
  int                 i;

  for (i = nsize - 1; i >= 0; i--)
    r = ((r << 64) | n[i]) % d;
  return ((mpi_limb_t) r);
}

/* q[0 .. nsize-1] = N / d, returns N mod d.  d != 0.  The running remainder
** is below d, so every partial quotient fits one limb. */
static
mpi_limb_t
ref_divmod_1 (
mpi_limb_t *        q,
const mpi_limb_t *  n,
int                 nsize,
mpi_limb_t          d)
{
  ref_u128            r = 0;
  int                 i;

  for (i = nsize - 1; i >= 0; i--) {
    ref_u128            cur = (r << 64) | n[i];

    q[i] = (mpi_limb_t) (cur / d);
    r = cur % d;
  }
  return ((mpi_limb_t) r);
}

/* ====================================================================== */
/* Reporting.                                                               */
/* ====================================================================== */

static
void
note_limbs (
hegel_testcase *    tc,
const char *        name,
const mpi_limb_t *  p,
int                 n)
{
  char                buf[4096];
  int                 off, i;

  off = snprintf (buf, sizeof (buf), "%s, %d limb(s), least significant first:", name, n);
  for (i = 0; i < n && off < (int) sizeof (buf) - 32; i++)
    off += snprintf (buf + off, sizeof (buf) - (size_t) off, " %016lx", (unsigned long) p[i]);
  if (i < n)
    snprintf (buf + off, sizeof (buf) - (size_t) off, " ...");
  hegel_note (tc, buf);
}

/* ====================================================================== */
/* Generators.                                                              */
/* ====================================================================== */

/* One limb: any value, or (drawn on purpose) one where 64-bit and 32-bit
** half-limb arithmetic changes behaviour.  __udiv_qrnnd_c and the generic
** umul_ppmm work on 32-bit halves, hence the half-limb patterns. */
static
mpi_limb_t
draw_limb (
hegel_testcase *    tc)
{
  static const mpi_limb_t edge[] = {
    0x0000000000000000UL, 0x0000000000000001UL, 0x0000000000000002UL,
    0x00000000ffffffffUL, 0x0000000100000000UL, 0x0000000100000001UL,
    0x7fffffffffffffffUL, 0x8000000000000000UL, 0x8000000000000001UL,
    0x80000000ffffffffUL, 0xffffffff00000000UL, 0xffffffff00000001UL,
    0xfffffffffffffffeUL, 0xffffffffffffffffUL
  };
  const int           n_edge = (int) (sizeof (edge) / sizeof (edge[0]));

  if (hegel_draw_bool (tc))
    return (edge[hegel_draw_int (tc, 0, n_edge - 1)]);
  return ((mpi_limb_t) hegel_draw_u64 (tc, 0, UINT64_MAX));
}

static
void
draw_limbs (
hegel_testcase *    tc,
mpi_limb_t *        p,
int                 n)
{
  int                 i;

  for (i = 0; i < n; i++)
    p[i] = draw_limb (tc);
}

/* A limb with its most significant bit set: what mpihelp_divrem() requires
** of the divisor's top limb (precondition 1). */
static
mpi_limb_t
draw_limb_normalized (
hegel_testcase *    tc)
{
  static const mpi_limb_t edge[] = {
    0x8000000000000000UL, 0x8000000000000001UL, 0x80000000ffffffffUL,
    0x8000000100000000UL, 0xffffffff00000000UL, 0xffffffff80000000UL,
    0xfffffffffffffffeUL, 0xffffffffffffffffUL
  };
  const int           n_edge = (int) (sizeof (edge) / sizeof (edge[0]));

  if (hegel_draw_bool (tc))
    return (edge[hegel_draw_int (tc, 0, n_edge - 1)]);
  return ((mpi_limb_t) hegel_draw_u64 (tc, LIMB_TOP_BIT, UINT64_MAX));
}

/* A non-zero limb with no other constraint: a divisor for mpihelp_mod_1()
** and mpihelp_divmod_1() ("no constraints on the value of the divisor";
** zero is excluded because the quotient does not exist). */
static
mpi_limb_t
draw_limb_nonzero (
hegel_testcase *    tc)
{
  static const mpi_limb_t edge[] = {
    0x0000000000000001UL, 0x0000000000000002UL, 0x0000000000000003UL,
    0x00000000ffffffffUL, 0x0000000100000000UL, 0x0000000100000001UL,
    0x7fffffffffffffffUL, 0x8000000000000000UL, 0x8000000000000001UL,
    0x80000000ffffffffUL, 0xffffffff00000000UL, 0xfffffffffffffffeUL,
    0xffffffffffffffffUL
  };
  const int           n_edge = (int) (sizeof (edge) / sizeof (edge[0]));

  if (hegel_draw_bool (tc))
    return (edge[hegel_draw_int (tc, 0, n_edge - 1)]);
  return ((mpi_limb_t) hegel_draw_u64 (tc, 1, UINT64_MAX));
}

/* A size in lo .. SIZE_SMALL, or (one case in two) lo .. SIZE_WIDE. */
static
int
draw_size (
hegel_testcase *    tc,
int                 lo)
{
  bool                wide = hegel_draw_bool (tc);

  return (hegel_draw_int (tc, lo, wide ? SIZE_WIDE : SIZE_SMALL));
}

/* A normalized divisor of dsize >= 1 limbs in d[]. */
static
void
gen_divisor (
hegel_testcase *    tc,
mpi_limb_t *        d,
int                 dsize)
{
  draw_limbs (tc, d, dsize - 1);
  d[dsize - 1] = draw_limb_normalized (tc);
}

/* A dividend of nsize >= dsize limbs in n[], for the normalized divisor
** d[0 .. dsize-1].  Every value of n[] is a valid input to mpihelp_divrem();
** the three shapes only make the rare branches common:
**
**   0  any limbs;
**   1  z zero limbs on top, then a run of dsize limbs with a value P <= D,
**      then any limbs.  With only zeros above it, P is the division's
**      running remainder when it gets there (or, for P == D, a quotient
**      limb of exactly 1).  P is either D - delta (delta 0..3), or a value
**      below D that shares the divisor's top limb and differs somewhere
**      lower: a remainder whose top limb equals the divisor's is the
**      "n0 == dX" / "n1 == d1" branch, where the estimate is all ones and
**      (for the second kind of P) may be one too large;
**   2  N = Q0 * D + R0 with Q0 drawn limb by limb (so quotient limbs of 0
**      and of all ones are common) and R0 one of 0, D - 1, or any value
**      below D: exact and almost-exact divisions.  With R0 = D - 1 the last
**      window is one short of a multiple of D, which for dsize >= 3 is the
**      classic way to make the estimate one too large after the two-limb
**      refinement (the add-back at mpih-div.c:355-358).
*/
static
void
gen_dividend (
hegel_testcase *    tc,
mpi_limb_t *        n,
int                 nsize,
const mpi_limb_t *  d,
int                 dsize)
{
  const int           qn = nsize - dsize;
  int                 shape = hegel_draw_int (tc, 0, 2);

  if (shape == 1) {
    int                 z = hegel_draw_int (tc, 0, qn);
    int                 base = nsize - z - dsize;   /* where the run P goes */
    mpi_limb_t *        p = n + base;
    bool                tied_top = hegel_draw_bool (tc);
    int                 i;

    draw_limbs (tc, n, base);
    for (i = 0; i < dsize; i++)
      p[i] = d[i];
    if (tied_top) {
      /* P below D with the same top limb: going down from the second limb,
      ** draw each limb no larger than the divisor's until one is smaller;
      ** the limbs below that one are free. */
      bool                tied = true;

      for (i = dsize - 2; i >= 0; i--) {
        if (tied) {
          p[i] = (mpi_limb_t) hegel_draw_u64 (tc, 0, d[i]);
          tied = (p[i] == d[i]);
        }
        else {
          p[i] = draw_limb (tc);
        }
      }
      if (tied) {                                   /* P == D so far: make it D - 1 */
        mpi_limb_t          one = 1;

        (void) ref_sub_from (p, dsize, &one, 1);
      }
    }
    else {
      mpi_limb_t          delta = (mpi_limb_t) hegel_draw_int (tc, 0, 3);

      /* D >= 2^63 > delta, so this cannot borrow out. */
      (void) ref_sub_from (p, dsize, &delta, 1);
    }
    for (i = nsize - z; i < nsize; i++)
      n[i] = 0;
  }
  else if (shape == 2) {
    mpi_limb_t *        q0 = hegel_alloc (tc, (size_t) (qn + 1) * sizeof (mpi_limb_t));
    mpi_limb_t *        r0 = hegel_alloc (tc, (size_t) dsize * sizeof (mpi_limb_t));
    int                 rkind = hegel_draw_int (tc, 0, 2);

    draw_limbs (tc, q0, qn);
    if (rkind == 1) {                             /* R0 = D - 1 */
      mpi_limb_t          one = 1;

      memcpy (r0, d, (size_t) dsize * sizeof (mpi_limb_t));
      (void) ref_sub_from (r0, dsize, &one, 1);
    }
    else if (rkind == 2) {                        /* any R0 < D */
      draw_limbs (tc, r0, dsize);
      /* D >= B^dsize / 2, so R0 - D < D whenever R0 >= D. */
      if (ref_cmp (r0, d, dsize) >= 0)
        (void) ref_sub_from (r0, dsize, d, dsize);
    }                                             /* rkind 0: R0 = 0 (hegel_alloc zeroes) */
    /* Q0 < B^qn and R0 < D, so Q0 * D + R0 < B^qn * D < B^nsize: it fits. */
    ref_mul (n, q0, qn, d, dsize);
    (void) ref_add_into (n, nsize, r0, dsize);
  }
  else {
    draw_limbs (tc, n, nsize);
  }
}

/* A dividend of nsize >= 0 limbs for the one-limb divisor d != 0 (which need
** not be normalized): any limbs, or N = Q0 * d + r0 with r0 one of 0, d - 1
** or any value below d. */
static
void
gen_dividend_1 (
hegel_testcase *    tc,
mpi_limb_t *        n,
int                 nsize,
mpi_limb_t          d)
{
  if (nsize >= 1 && hegel_draw_bool (tc)) {
    mpi_limb_t *        q0 = hegel_alloc (tc, (size_t) nsize * sizeof (mpi_limb_t));
    int                 rkind = hegel_draw_int (tc, 0, 2);
    mpi_limb_t          r0;

    draw_limbs (tc, q0, nsize - 1);
    if (rkind == 0)
      r0 = 0;
    else if (rkind == 1)
      r0 = d - 1;
    else
      r0 = (mpi_limb_t) hegel_draw_u64 (tc, 0, d - 1);
    /* Q0 < B^(nsize-1) and r0 < d, so Q0 * d + r0 < B^nsize: it fits. */
    ref_mul (n, q0, nsize - 1, &d, 1);
    (void) ref_add_into (n, nsize, &r0, 1);
  }
  else {
    draw_limbs (tc, n, nsize);
  }
}

/* ====================================================================== */
/* The oracle for mpihelp_divrem().                                         */
/* ====================================================================== */

/* Checks what mpihelp_divrem() promises (mpih-div.c:171-186), given
**
**   n0[0 .. nsize-1]   the dividend as it was BEFORE the call,
**   d[0 .. dsize-1]    the divisor,
**   q[0 .. qn-1]       the quotient limbs it wrote, qn = nsize - dsize + qextra,
**   msq                its return value,
**   r[0 .. dsize-1]    the remainder it left in the low limbs of NP:
**
**     msq is 0 or 1;
**     R < D;
**     (msq * B^qn + Q) * D + R == N * B^qextra        (B = 2^64).
**
** Euclidean division has exactly one answer, so the last two lines pin every
** limb of Q and R down: no second division algorithm is needed, only a
** multiplication and an addition (ref_mul, ref_add_into).
*/
static
void
check_divrem (
hegel_testcase *    tc,
const mpi_limb_t *  n0,
int                 nsize,
const mpi_limb_t *  d,
int                 dsize,
const mpi_limb_t *  q,
int                 qextra,
mpi_limb_t          msq,
const mpi_limb_t *  r)
{
  const int           qn = nsize - dsize + qextra;
  const int           pn = qn + 1 + dsize;          /* == nsize + qextra + 1 */
  mpi_limb_t *        qfull = hegel_alloc (tc, (size_t) (qn + 1) * sizeof (mpi_limb_t));
  mpi_limb_t *        prod  = hegel_alloc (tc, (size_t) pn * sizeof (mpi_limb_t));
  mpi_limb_t *        want  = hegel_alloc (tc, (size_t) pn * sizeof (mpi_limb_t));
  mpi_limb_t          carry;
  int                 i;

  HEGEL_ASSERT (msq <= 1,
                "most significant quotient limb is %lu, documented as \"always 0 or 1\"",
                (unsigned long) msq);
  HEGEL_ASSERT (ref_cmp (r, d, dsize) < 0,
                "remainder >= divisor (nsize=%d dsize=%d qextra=%d): top limbs r=%016lx d=%016lx",
                nsize, dsize, qextra,
                (unsigned long) r[dsize - 1], (unsigned long) d[dsize - 1]);

  for (i = 0; i < qn; i++)
    qfull[i] = q[i];
  qfull[qn] = msq;

  ref_mul (prod, qfull, qn + 1, d, dsize);
  carry = ref_add_into (prod, pn, r, dsize);

  for (i = 0; i < nsize; i++)                       /* want = N * B^qextra; hegel_alloc zeroed it */
    want[qextra + i] = n0[i];

  HEGEL_ASSERT (carry == 0,
                "Q*D + R overflows %d limbs (nsize=%d dsize=%d qextra=%d msq=%lu)",
                pn, nsize, dsize, qextra, (unsigned long) msq);
  for (i = pn - 1; i >= 0; i--) {
    HEGEL_ASSERT (prod[i] == want[i],
                  "Q*D + R != N*B^qextra at limb %d of %d: got %016lx, want %016lx "
                  "(nsize=%d dsize=%d qextra=%d msq=%lu)",
                  i, pn, (unsigned long) prod[i], (unsigned long) want[i],
                  nsize, dsize, qextra, (unsigned long) msq);
  }
}

#endif /* MPIH_DIV_COMMON_H */
