/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** hip04_boot_secondary (arch/arm/mach-hisi/platmcpm.c): input contract.
**
** For a logical CPU whose mpidr has arbitrary affinity bytes:
**   - before init (sysctrl NULL): -ENODEV, nothing touched;
**   - cluster >= 4 or cpu >= 4: -EINVAL, no register write, no IPI, CPU
**     table unchanged;
**   - otherwise 0; a CPU whose slot was 0 gets its cores unreset (reset
**     status bits clear), its cluster's snoop filter on, exactly one wake-up
**     IPI and slot 1; a second call on the same CPU (slot != 0) only bumps
**     the slot: no register write, no IPI.
**   - boot_lock balanced on every path.
*/
#include "hisi_shim.h"
#include "arch/arm/mach-hisi/platmcpm.c"
#include "hisi_model.h"

static void test_boot_secondary_contract (hegel_testcase *tc)
{
  char note[160];
  int inited = HEGEL_DRAW_INT (0, 4) != 0;
  unsigned int cl, cp, l = 1, c, p;
  int before[HIP04_MAX_CLUSTERS][HIP04_MAX_CPUS_PER_CLUSTER], ret, prev;
  unsigned long writes, ipis;
  u32 core_bits;

  hisi_boot_mpidr = hisi_mpidr ((unsigned int) HEGEL_DRAW_INT (0, 3),
                                (unsigned int) HEGEL_DRAW_INT (0, 3));
  hisi_logical_map[0] = hisi_boot_mpidr;
  hisi_hw_power_on_reset ();
  if (inited) {
    hisi_dt_all_ok ();
    HEGEL_ASSERT (hip04_smp_init () == 0, "init failed with a good device tree");
  }

  /* Affinity bytes: small values most of the time, the full byte sometimes. */
  cl = (unsigned int) (HEGEL_DRAW_INT (0, 3) ? HEGEL_DRAW_INT (0, 5) : HEGEL_DRAW_INT (0, 255));
  cp = (unsigned int) (HEGEL_DRAW_INT (0, 3) ? HEGEL_DRAW_INT (0, 5) : HEGEL_DRAW_INT (0, 255));
  hisi_logical_map[l] = hisi_mpidr (cl, cp) | ((u32) HEGEL_DRAW_INT (0, 255) << 16);
  snprintf (note, sizeof note, "inited=%d boot=%#x target mpidr=%#x", inited, hisi_boot_mpidr,
            hisi_logical_map[l]);
  hegel_note (tc, note);

  memcpy (before, hip04_cpu_table, sizeof before);
  writes = hisi_mmio_writes;
  ipis = hisi_ipis[l];
  hisi_spin = 0;
  ret = hip04_boot_secondary (l, NULL);
  HEGEL_ASSERT (hisi_locks_held == 0, "boot_lock held after boot_secondary (ret %d)", ret);

  if (!inited) {
    HEGEL_ASSERT (ret == -ENODEV, "ret=%d before init, want -ENODEV", ret);
    HEGEL_ASSERT (hisi_mmio_writes == writes && hisi_ipis[l] == ipis, "side effect before init");
    return;
  }
  if (cl >= HIP04_MAX_CLUSTERS || cp >= HIP04_MAX_CPUS_PER_CLUSTER) {
    HEGEL_ASSERT (ret == -EINVAL, "ret=%d for out-of-range cluster %u cpu %u", ret, cl, cp);
    HEGEL_ASSERT (hisi_mmio_writes == writes, "register write for a rejected CPU");
    HEGEL_ASSERT (hisi_ipis[l] == ipis, "IPI sent to a rejected CPU");
    HEGEL_ASSERT (!memcmp (before, hip04_cpu_table, sizeof before), "table changed on -EINVAL");
    return;
  }

  HEGEL_ASSERT (ret == 0, "ret=%d for in-range cluster %u cpu %u", ret, cl, cp);
  prev = before[cl][cp];
  HEGEL_ASSERT (hip04_cpu_table[cl][cp] == prev + 1, "slot %d -> %d", prev,
                hip04_cpu_table[cl][cp]);
  for (c = 0; c < HIP04_MAX_CLUSTERS; c++)
    for (p = 0; p < HIP04_MAX_CPUS_PER_CLUSTER; p++)
      if (c != cl || p != cp)
        HEGEL_ASSERT (hip04_cpu_table[c][p] == before[c][p], "other slot [%u][%u] changed", c, p);
  if (prev == 0) {
    core_bits = CORE_RESET_STATUS (cp) | NEON_RESET_STATUS (cp) | CORE_DEBUG_RESET_STATUS (cp);
    HEGEL_ASSERT (hisi_ipis[l] == ipis + 1, "%lu IPIs for a fresh boot", hisi_ipis[l] - ipis);
    HEGEL_ASSERT ((*hisi_status (cl) & core_bits) == 0, "cores still in reset: status %#x",
                  *hisi_status (cl));
    HEGEL_ASSERT ((*hisi_status (cl) & CLUSTER_DEBUG_RESET_STATUS) == 0,
                  "cluster debug still in reset: status %#x", *hisi_status (cl));
    HEGEL_ASSERT (hisi_snoop_on (cl), "snoop filter of cluster %u off after boot", cl);
  } else {
    HEGEL_ASSERT (hisi_mmio_writes == writes, "register write when the CPU was already up");
    HEGEL_ASSERT (hisi_ipis[l] == ipis, "IPI when the CPU was already up");
  }

  /* Second call: already up. */
  writes = hisi_mmio_writes;
  ipis = hisi_ipis[l];
  prev = hip04_cpu_table[cl][cp];
  ret = hip04_boot_secondary (l, NULL);
  HEGEL_ASSERT (ret == 0 && hip04_cpu_table[cl][cp] == prev + 1, "second boot: ret %d slot %d",
                ret, hip04_cpu_table[cl][cp]);
  HEGEL_ASSERT (hisi_mmio_writes == writes && hisi_ipis[l] == ipis,
                "second boot touched hardware");
  HEGEL_ASSERT (hisi_locks_held == 0, "boot_lock held after second boot");
}

int main (void)
{
  hegel_run_test_n (test_boot_secondary_contract, 1000);
  return 0;
}
