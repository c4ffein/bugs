/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Small contracts of arch/arm/mach-hisi/platmcpm.c:
**   - hip04_set_snoop_filter(cluster, on) sets (on != 0) or clears exactly
**     bit `cluster` of FAB_SF_MODE and leaves every other bit as it was;
**   - hip04_cluster_is_down(c) is true iff all four slots of cluster c are 0;
**   - hip04_cpu_kill on a CPU whose slot is 0 but that never reaches WFI
**     gives up: returns 0 after TIMEOUT_MSEC / POLL_MSEC polls, puts nothing
**     in reset, leaves the snoop filter alone and boot_lock released.
*/
#include "hisi_shim.h"
#include "arch/arm/mach-hisi/platmcpm.c"
#include "hisi_model.h"

static void test_snoop_filter (hegel_testcase *tc)
{
  u32 init = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  unsigned int cluster = (unsigned int) HEGEL_DRAW_INT (0, HIP04_MAX_CLUSTERS - 1);
  unsigned int on = (unsigned int) HEGEL_DRAW_INT (0, 2);   /* 2: any non-zero means on */
  u32 want = on ? (init | (1u << cluster)) : (init & ~(1u << cluster));

  fabric = hisi_fabric_mem;
  hisi_fabric_mem[FAB_SF_MODE / 4] = init;
  hisi_spin = 0;
  hip04_set_snoop_filter (cluster, on);
  HEGEL_ASSERT (hisi_fabric_mem[FAB_SF_MODE / 4] == want,
                "snoop(%u, %u) on %#x gave %#x, want %#x", cluster, on, init,
                hisi_fabric_mem[FAB_SF_MODE / 4], want);
}

static void test_cluster_is_down (hegel_testcase *tc)
{
  unsigned int c = (unsigned int) HEGEL_DRAW_INT (0, HIP04_MAX_CLUSTERS - 1), i, p;
  int any = 0;

  for (i = 0; i < HIP04_MAX_CLUSTERS; i++)
    for (p = 0; p < HIP04_MAX_CPUS_PER_CLUSTER; p++)
      hip04_cpu_table[i][p] = HEGEL_DRAW_INT (0, 3) ? 0 : HEGEL_DRAW_INT (0, 2);
  for (p = 0; p < HIP04_MAX_CPUS_PER_CLUSTER; p++)
    any |= hip04_cpu_table[c][p] != 0;
  HEGEL_ASSERT (hip04_cluster_is_down (c) == !any, "cluster_is_down(%u)=%d, any slot set=%d", c,
                hip04_cluster_is_down (c), any);
}

static void test_kill_timeout (hegel_testcase *tc)
{
  unsigned int cl = (unsigned int) HEGEL_DRAW_INT (0, 3), cp = (unsigned int) HEGEL_DRAW_INT (0, 3);
  unsigned int bc = (unsigned int) HEGEL_DRAW_INT (0, 3), bp = (unsigned int) HEGEL_DRAW_INT (0, 3);
  u32 status_before, snoop_before;
  int r;

  hegel_assume (tc, cl != bc || cp != bp);
  hisi_boot_mpidr = hisi_mpidr (bc, bp);
  hisi_logical_map[0] = hisi_boot_mpidr;
  hisi_logical_map[1] = hisi_mpidr (cl, cp);
  hisi_hw_power_on_reset ();
  hisi_dt_all_ok ();
  HEGEL_ASSERT (hip04_smp_init () == 0, "init failed");
  /* The CPU was never booted and its core is out of reset but not in WFI
  ** (drawn: either reset state for the core bits). */
  if (HEGEL_DRAW_BOOL ())
    *hisi_status (cl) &= ~(u32) CORE_RESET_STATUS (cp);
  *hisi_status (cl) &= ~(u32) CORE_WFI_STATUS (cp);
  status_before = *hisi_status (cl);
  snoop_before = hisi_fabric_mem[FAB_SF_MODE / 4];
  hisi_msleeps = 0;
  hisi_spin = 0;

  r = hip04_cpu_kill (1);
  HEGEL_ASSERT (r == 0, "kill of a CPU that never reached WFI returned %d", r);
  HEGEL_ASSERT (hisi_locks_held == 0, "boot_lock held after a timed-out kill");
  HEGEL_ASSERT (hisi_msleeps == TIMEOUT_MSEC / POLL_MSEC, "%lu polls, want %d", hisi_msleeps,
                TIMEOUT_MSEC / POLL_MSEC);
  HEGEL_ASSERT (*hisi_status (cl) == status_before, "status %#x -> %#x on a timed-out kill",
                status_before, *hisi_status (cl));
  HEGEL_ASSERT (hisi_fabric_mem[FAB_SF_MODE / 4] == snoop_before,
                "snoop filter changed on a timed-out kill");
}

int main (void)
{
  hegel_run_test_n (test_snoop_filter, 500);
  hegel_run_test_n (test_cluster_is_down, 500);
  hegel_run_test_n (test_kill_timeout, 300);
  return 0;
}
