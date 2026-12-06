/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rust/helpers/math.c as a 64-bit architecture without an asm override
** builds it (arm64, riscv, loongarch): <asm/div64.h> is asm-generic, so
** rust_helper_mul_u64_add_u64_div_u64 calls the generic long division of
** lib/math/div64.c with the native __int128 product and BITS_PER_ITER 32 —
** the configuration lib/math/test_mul_u64_u64_div_u64.c never compiles.
** Also the portable (no CONFIG_ARCH_SUPPORTS_INT128) multiply-shift helpers
** of include/linux/math64.h and include/vdso/math64.h, and
** iter_div_u64_rem, each against an unsigned __int128 oracle. */
#define KSHIM_GENERIC_DIV64 1
#include "math_gen.h"

#define __rust_helper
#include "rust/helpers/math.c"
#include "lib/math/div64.c"

static void
test_helper_free (hegel_testcase * tc)
{
  u64 a = rh_draw_u64 (tc), b = rh_draw_u64 (tc), c = rh_draw_u64 (tc);
  u64 d = rh_draw_nonzero_u64 (tc);
  rh_u128 q = ((rh_u128) a * b + c) / d;
  char m[200];
  snprintf (m, sizeof m, "a=%#llx b=%#llx c=%#llx d=%#llx", a, b, c, d);
  hegel_note (tc, m);
  u64 got = rust_helper_mul_u64_add_u64_div_u64 (a, b, c, d);
  if (RH_HI (q) != 0)
    HEGEL_ASSERT (got == ~0ULL, "overflow: got %#llx, want ~0", got);
  else
    HEGEL_ASSERT (got == (u64) q, "got %#llx, want %#llx", got, RH_LO (q));
}

static void
test_helper_constructed (hegel_testcase * tc)
{
  u64 d = rh_draw_nonzero_u64 (tc);
  u64 q = rh_draw_u64 (tc);
  u64 r = hegel_draw_u64 (tc, 0, d - 1);
  bool swap = hegel_draw_bool (tc);
  u64 a = swap ? d : q, b = swap ? q : d;
  char m[200];
  snprintf (m, sizeof m, "a=%#llx b=%#llx r=%#llx d=%#llx", a, b, r, d);
  hegel_note (tc, m);
  u64 got = rust_helper_mul_u64_add_u64_div_u64 (a, b, r, d);
  HEGEL_ASSERT (got == q, "got %#llx, want %#llx", got, q);
  /* the roundup form on an exact multiple must give the exact quotient */
  if (r == 0) {
    u64 up = mul_u64_u64_div_u64_roundup (a, b, d);
    HEGEL_ASSERT (up == q, "roundup of exact multiple = %#llx, want %#llx", up, q);
  }
}

/* mul_u64_u64_shr: the low 64 bits of (a * b) >> shift, shift 0..127. */
static void
test_mul_u64_u64_shr (hegel_testcase * tc)
{
  u64 a = rh_draw_u64 (tc), b = rh_draw_u64 (tc);
  unsigned int shift = (unsigned int) hegel_draw_int (tc, 0, 127);
  u64 want = (u64) (((rh_u128) a * b) >> shift);
  u64 got = mul_u64_u64_shr (a, b, shift);
  HEGEL_ASSERT (got == want, "mul_u64_u64_shr(%#llx, %#llx, %u) = %#llx, want %#llx",
                a, b, shift, got, want);
}

/* mul_u64_u32_shr and mul_u64_u32_add_u64_shr (vdso): the portable forms
** shift the high half left by 32 - shift, so their domain is shift <= 32
** (the clocksource range). */
static void
test_mul_u64_u32_shr (hegel_testcase * tc)
{
  u64 a = rh_draw_u64 (tc);
  u32 mul = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u64 add = rh_draw_u64 (tc);
  unsigned int shift = (unsigned int) hegel_draw_int (tc, 0, 32);

  u64 want = (u64) (((rh_u128) a * mul) >> shift);
  u64 got = mul_u64_u32_shr (a, mul, shift);
  HEGEL_ASSERT (got == want, "mul_u64_u32_shr(%#llx, %#x, %u) = %#llx, want %#llx",
                a, mul, shift, got, want);

  u64 want2 = (u64) ((((rh_u128) a * mul) + add) >> shift);
  u64 got2 = mul_u64_u32_add_u64_shr (a, mul, add, shift);
  HEGEL_ASSERT (got2 == want2,
                "mul_u64_u32_add_u64_shr(%#llx, %#x, %#llx, %u) = %#llx, want %#llx",
                a, mul, add, shift, got2, want2);
}

/* mul_s64_u64_shr: sign-magnitude, (|a| * b) >> shift with a's sign put
** back — including a = S64_MIN, whose magnitude abs() must still yield. */
static void
test_mul_s64_u64_shr (hegel_testcase * tc)
{
  s64 a = (s64) rh_draw_u64 (tc);
  u64 b = rh_draw_u64 (tc);
  unsigned int shift = (unsigned int) hegel_draw_int (tc, 0, 127);
  u64 mag = a < 0 ? -(u64) a : (u64) a;
  u64 want = (u64) (((rh_u128) mag * b) >> shift);
  if (a < 0)
    want = -want;
  u64 got = mul_s64_u64_shr (a, b, shift);
  HEGEL_ASSERT (got == want, "mul_s64_u64_shr(%lld, %#llx, %u) = %#llx, want %#llx",
                a, b, shift, got, want);
}

/* Generic mul_u64_u32_div: (a * mul) / div when the quotient fits. */
static void
test_mul_u64_u32_div (hegel_testcase * tc)
{
  u64 a = rh_draw_u64 (tc);
  u32 mul = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 div = (u32) hegel_draw_u64 (tc, 1, UINT32_MAX);
  rh_u128 q = (rh_u128) a * mul / div;
  hegel_assume (tc, RH_HI (q) == 0);
  u64 got = mul_u64_u32_div (a, mul, div);
  HEGEL_ASSERT (got == (u64) q, "mul_u64_u32_div(%#llx, %u, %u) = %#llx, want %#llx",
                a, mul, div, got, RH_LO (q));
}

/* iter_div_u64_rem: quotient and remainder, for dividends a small multiple
** of the divisor (its documented use). */
static void
test_iter_div (hegel_testcase * tc)
{
  u32 divisor = (u32) hegel_draw_u64 (tc, 1, UINT32_MAX);
  u64 q = hegel_draw_u64 (tc, 0, 2000);
  u64 r = hegel_draw_u64 (tc, 0, divisor - 1);
  u64 dividend = q * divisor + r;
  u64 rem = ~0ULL;
  u32 got = iter_div_u64_rem (dividend, divisor, &rem);
  HEGEL_ASSERT (got == q && rem == r, "iter_div_u64_rem(%llu, %u) = %u rem %llu, want %llu rem %llu",
                dividend, divisor, got, rem, (unsigned long long) q, (unsigned long long) r);
}

int
main (void)
{
  hegel_run_test_n (test_helper_free, 2000);
  hegel_run_test_n (test_helper_constructed, 2000);
  hegel_run_test_n (test_mul_u64_u64_shr, 1000);
  hegel_run_test_n (test_mul_u64_u32_shr, 1000);
  hegel_run_test_n (test_mul_s64_u64_shr, 1000);
  hegel_run_test_n (test_mul_u64_u32_div, 500);
  hegel_run_test_n (test_iter_div, 500);
  return 0;
}
