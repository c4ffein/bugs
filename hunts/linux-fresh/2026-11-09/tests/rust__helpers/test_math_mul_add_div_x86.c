/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rust/helpers/math.c: rust_helper_mul_u64_add_u64_div_u64 on x86-64 is the
** inline-asm mul/add/div of arch/x86/include/asm/div64.h.  Three-way
** differential against
**   - the generic long division of lib/math/div64.c, compiled twice the way
**     lib/math/test_mul_u64_u64_div_u64.c does (32-bit chunked product,
**     BITS_PER_ITER 32 and BITS_PER_ITER 16 — the 32-bit-long variant), and
**   - an unsigned __int128 oracle.
** Kernel-doc (math64.h): returns (a * b + c) / d; the generic code returns
** ~0 when the quotient does not fit in a u64.  The x86 asm traps (#DE) on
** overflow, so it is only called when the quotient fits. */
#include "math_gen.h"

#define __rust_helper
#include "rust/helpers/math.c"

/* Compile the generic code, as lib/math/test_mul_u64_u64_div_u64.c does. */
#define div_s64_rem div_s64_rem
#define div64_u64_rem div64_u64_rem
#define div64_s64_rem div64_s64_rem
#define div64_u64 div64_u64
#define div64_s64 div64_s64
#define iter_div_u64_rem iter_div_u64_rem

#undef mul_u64_add_u64_div_u64
#define mul_u64_add_u64_div_u64 test_mul_u64_add_u64_div_u64
#define test_mul_u64_add_u64_div_u64 test_mul_u64_add_u64_div_u64
#include "lib/math/div64.c"
static u64 (*const gen_b32) (u64, u64, u64, u64) = test_mul_u64_add_u64_div_u64;

#undef test_mul_u64_add_u64_div_u64
#define test_mul_u64_add_u64_div_u64 test_mul_u64_add_u64_div_u64_32bit
#undef BITS_PER_ITER
#define BITS_PER_ITER 16
#define mul_u64_u64_add_u64 mul_u64_u64_add_u64_32bit
#undef mul_u64_long_add_u64
#undef add_u64_long
#undef mul_add
#include "lib/math/div64.c"
static u64 (*const gen_b16) (u64, u64, u64, u64) = test_mul_u64_add_u64_div_u64_32bit;

static void
note_inputs (hegel_testcase * tc, u64 a, u64 b, u64 c, u64 d)
{
  char m[200];
  snprintf (m, sizeof m, "a=%#llx b=%#llx c=%#llx d=%#llx", a, b, c, d);
  hegel_note (tc, m);
}

/* Free inputs: any a, b, c and a non-zero d. */
static void
test_free (hegel_testcase * tc)
{
  u64 a = rh_draw_u64 (tc), b = rh_draw_u64 (tc), c = rh_draw_u64 (tc);
  u64 d = rh_draw_nonzero_u64 (tc);
  rh_u128 n = (rh_u128) a * b + c;     /* < 2^128: (2^64-1)^2 + 2^64-1 fits */
  rh_u128 q = n / d;
  note_inputs (tc, a, b, c, d);

  u64 g32 = gen_b32 (a, b, c, d);
  u64 g16 = gen_b16 (a, b, c, d);
  if (RH_HI (q) != 0) {
    HEGEL_ASSERT (g32 == ~0ULL, "overflow: generic(BITS 32) = %#llx, want ~0", g32);
    HEGEL_ASSERT (g16 == ~0ULL, "overflow: generic(BITS 16) = %#llx, want ~0", g16);
    return;
  }
  u64 want = (u64) q;
  u64 x86 = rust_helper_mul_u64_add_u64_div_u64 (a, b, c, d);
  HEGEL_ASSERT (x86 == want, "x86 helper = %#llx, want %#llx", x86, want);
  HEGEL_ASSERT (g32 == want, "generic(BITS 32) = %#llx, want %#llx", g32, want);
  HEGEL_ASSERT (g16 == want, "generic(BITS 16) = %#llx, want %#llx", g16, want);
}

/* Constructed inputs with a known exact quotient: a * b + c = q * d + r,
** r < d.  This reaches quotients right up to U64_MAX with a large high
** half, where the digit-guess correction loop of the generic code works
** hardest. */
static void
test_constructed (hegel_testcase * tc)
{
  u64 d = rh_draw_nonzero_u64 (tc);
  u64 q = rh_draw_u64 (tc);
  u64 r = hegel_draw_u64 (tc, 0, d - 1);
  bool swap = hegel_draw_bool (tc);
  u64 a = swap ? d : q, b = swap ? q : d;
  note_inputs (tc, a, b, r, d);

  u64 x86 = rust_helper_mul_u64_add_u64_div_u64 (a, b, r, d);
  u64 g32 = gen_b32 (a, b, r, d);
  u64 g16 = gen_b16 (a, b, r, d);
  HEGEL_ASSERT (x86 == q, "x86 helper = %#llx, want %#llx", x86, q);
  HEGEL_ASSERT (g32 == q, "generic(BITS 32) = %#llx, want %#llx", g32, q);
  HEGEL_ASSERT (g16 == q, "generic(BITS 16) = %#llx, want %#llx", g16, q);
}

/* mul_u64_u64_div_u64_roundup(a, b, d) is mul_u64_add_u64_div_u64(a, b,
** d - 1, d): the kernel-doc promises (a * b + d - 1) / d, i.e. the ceiling.
** Checked on the generic code (it saturates instead of trapping), and on the
** x86 helper when the ceiling fits. */
static void
test_roundup (hegel_testcase * tc)
{
  u64 a = rh_draw_u64 (tc), b = rh_draw_u64 (tc);
  u64 d = rh_draw_nonzero_u64 (tc);
  rh_u128 p = (rh_u128) a * b;
  rh_u128 ceil = p / d + (p % d != 0);
  note_inputs (tc, a, b, d - 1, d);

  u64 g32 = gen_b32 (a, b, d - 1, d);
  u64 g16 = gen_b16 (a, b, d - 1, d);
  if (RH_HI (ceil) != 0) {
    HEGEL_ASSERT (g32 == ~0ULL && g16 == ~0ULL, "roundup overflow: %#llx %#llx", g32, g16);
    return;
  }
  HEGEL_ASSERT (g32 == (u64) ceil, "roundup generic(32) = %#llx, want %#llx", g32,
                (unsigned long long) (u64) ceil);
  HEGEL_ASSERT (g16 == (u64) ceil, "roundup generic(16) = %#llx, want %#llx", g16,
                (unsigned long long) (u64) ceil);
  u64 x86 = rust_helper_mul_u64_add_u64_div_u64 (a, b, d - 1, d);
  HEGEL_ASSERT (x86 == (u64) ceil, "roundup x86 = %#llx, want %#llx", x86,
                (unsigned long long) (u64) ceil);
}

/* x86 mul_u64_u32_div (the same asm with add = 0) against the oracle. */
static void
test_mul_u64_u32_div_x86 (hegel_testcase * tc)
{
  u64 a = rh_draw_u64 (tc);
  u32 mul = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 div = (u32) hegel_draw_u64 (tc, 1, UINT32_MAX);
  rh_u128 q = (rh_u128) a * mul / div;
  hegel_assume (tc, RH_HI (q) == 0);
  u64 got = mul_u64_u32_div (a, mul, div);
  HEGEL_ASSERT (got == (u64) q, "mul_u64_u32_div(%#llx, %u, %u) = %#llx, want %#llx",
                a, mul, div, got, (unsigned long long) (u64) q);
}

int
main (void)
{
  hegel_run_test_n (test_free, 2000);
  hegel_run_test_n (test_constructed, 2000);
  hegel_run_test_n (test_roundup, 1000);
  hegel_run_test_n (test_mul_u64_u32_div_x86, 500);
  return 0;
}
