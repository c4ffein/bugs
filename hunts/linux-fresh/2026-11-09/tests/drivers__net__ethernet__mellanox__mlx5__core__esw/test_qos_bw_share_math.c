/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** The arithmetic helpers of drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c
** against exact (64-bit) references:
**   esw_qos_calc_bw_share(value, divider, fw_max)
**     = 0 if divider == 0, else min(fw_max, max(ceil(value / divider), 1));
**   esw_qos_calculate_tc_bw_divider(tc_bw)
**     = the sum of the eight tc_bw values, without WARN, whenever one is
**       non-zero (devlink passes any u32 per traffic class);
**   esw_qos_tc_bw_disabled(tc_bw) iff all eight are 0.
**
** Reading the code: DIV_ROUND_UP(value, divider) is computed in u32, so it
** wraps when value + divider - 1 > U32_MAX, and the tc_bw sum is a u32 that
** wraps (to 0 for e.g. two values of 2^31, hitting the WARN_ON).  Expected
** red; test_qos_leaf_tc_bw.c shows the effect end to end.
*/
#include "eswitch.h"
#include "drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c"

static u32 draw_u32 (hegel_testcase *tc)
{
  switch (HEGEL_DRAW_INT (0, 3)) {
  case 0: return (u32) HEGEL_DRAW_INT (0, 200);
  case 1: return (u32) HEGEL_DRAW_INT (0, 1 << 20);
  case 2: return UINT32_MAX - (u32) HEGEL_DRAW_INT (0, 1000);
  default: return (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  }
}

static void test_calc_bw_share (hegel_testcase *tc)
{
  u32 value = draw_u32 (tc), divider = draw_u32 (tc), fw_max = draw_u32 (tc);
  u64 ref, q;
  u32 got;

  if (divider == 0) {
    ref = 0;
  } else {
    q = ((u64) value + divider - 1) / divider;
    if (q < MLX5_MIN_BW_SHARE)
      q = MLX5_MIN_BW_SHARE;
    ref = q < fw_max ? q : fw_max;
  }
  got = esw_qos_calc_bw_share (value, divider, fw_max);
  HEGEL_ASSERT (got == ref, "calc_bw_share(%u, %u, %u) = %u, exact %llu", value, divider, fw_max,
                got, (unsigned long long) ref);
}

static void test_tc_bw_divider (hegel_testcase *tc)
{
  u32 tc_bw[DEVLINK_RATE_TCS_MAX];
  u64 sum = 0;
  u32 got;
  int i, any = 0;

  for (i = 0; i < DEVLINK_RATE_TCS_MAX; i++) {
    tc_bw[i] = HEGEL_DRAW_INT (0, 2) ? 0 : draw_u32 (tc);
    sum += tc_bw[i];
    any |= tc_bw[i] != 0;
  }
  hegel_assume (tc, any);
  HEGEL_ASSERT (!esw_qos_tc_bw_disabled (tc_bw), "tc_bw_disabled with a non-zero entry");
  mlx5_shim_warns = 0;
  got = esw_qos_calculate_tc_bw_divider (tc_bw);
  HEGEL_ASSERT (mlx5_shim_warns == 0, "WARN_ON for tc_bw summing to %llu",
                (unsigned long long) sum);
  HEGEL_ASSERT (got == sum, "tc_bw divider %u, exact sum %llu", got, (unsigned long long) sum);
}

static void test_tc_bw_disabled (hegel_testcase *tc)
{
  u32 tc_bw[DEVLINK_RATE_TCS_MAX] = { 0 };
  int i, any = 0;

  for (i = 0; i < DEVLINK_RATE_TCS_MAX; i++)
    if (HEGEL_DRAW_INT (0, 3) == 0) {
      tc_bw[i] = (u32) HEGEL_DRAW_INT (0, 3);
      any |= tc_bw[i] != 0;
    }
  HEGEL_ASSERT (esw_qos_tc_bw_disabled (tc_bw) == !any, "tc_bw_disabled=%d, any non-zero=%d",
                esw_qos_tc_bw_disabled (tc_bw), any);
}

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_calc_bw_share, 1000);
  r |= hegel_run_test_result_n (test_tc_bw_divider, 1000);
  r |= hegel_run_test_result_n (test_tc_bw_disabled, 300);
  return r;
}
