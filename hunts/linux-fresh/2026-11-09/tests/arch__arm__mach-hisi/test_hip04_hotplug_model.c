/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** HiP04 CPU hotplug (arch/arm/mach-hisi/platmcpm.c) against a per-CPU model.
**
** A random topology (1..16 logical CPUs on distinct (cluster, cpu) slots,
** logical 0 = boot CPU) goes through hip04_smp_init, then a random sequence
** of hotplug steps that follow the generic protocol:
**   boot   OFF   -> ON     hip04_boot_secondary returns 0
**   die    ON    -> DYING  hip04_cpu_die runs on the CPU and parks in wfi()
**   kill   DYING -> OFF    hip04_cpu_kill returns 1 (CPU reached WFI)
**   kill   ON (refused)    hip04_cpu_kill returns 0, nothing changes
**   race   ON    -> ON     a boot request ahead of the CPU's own die: boot
**                          returns 0 (slot 2), then die returns normally
**                          ("A power_up request went ahead of us")
**   oob    boot of an out-of-range mpidr -> -EINVAL
** Invariants after every step:
**   - CPU table slot == 1 for ON CPUs, 0 for DYING/OFF ones and free slots;
**   - a cluster with an ON CPU has its snoop filter on; a cluster whose
**     mapped CPUs are all OFF has it off;
**   - ON CPUs are out of reset, killed CPUs are in reset;
**   - die flushes "all" exactly when its CPU is the cluster's last running
**     one ("louis" otherwise), with no lock held, and parks with no lock;
**   - no lock is held between steps.
*/
#include "hisi_shim.h"
#include "arch/arm/mach-hisi/platmcpm.c"
#include "hisi_model.h"

enum { S_OFF, S_ON, S_DYING };
static const char *const st_name[] = { "OFF", "ON", "DYING" };

#define NSLOTS (HIP04_MAX_CLUSTERS * HIP04_MAX_CPUS_PER_CLUSTER)

static int ncpu;
static int st[NSLOTS];
static unsigned int lc_cluster[NSLOTS], lc_cpu[NSLOTS];

static int cluster_has (unsigned int c, int state, int except)
{
  int l;
  for (l = 0; l < ncpu; l++)
    if (l != except && lc_cluster[l] == c && st[l] == state)
      return 1;
  return 0;
}

static void check_invariants (hegel_testcase *tc, int step)
{
  unsigned int c, p;
  int l, want, all_off;
  u32 core;

  HEGEL_ASSERT (hisi_locks_held == 0, "step %d: lock held between steps", step);
  for (c = 0; c < HIP04_MAX_CLUSTERS; c++)
    for (p = 0; p < HIP04_MAX_CPUS_PER_CLUSTER; p++) {
      want = 0;
      for (l = 0; l < ncpu; l++)
        if (lc_cluster[l] == c && lc_cpu[l] == p && st[l] == S_ON)
          want = 1;
      HEGEL_ASSERT (hip04_cpu_table[c][p] == want, "step %d: table[%u][%u]=%d, model %d",
                    step, c, p, hip04_cpu_table[c][p], want);
    }
  for (c = 0; c < HIP04_MAX_CLUSTERS; c++) {
    if (cluster_has (c, S_ON, -1))
      HEGEL_ASSERT (hisi_snoop_on (c), "step %d: cluster %u runs a CPU with its snoop filter off",
                    step, c);
    all_off = !cluster_has (c, S_ON, -1) && !cluster_has (c, S_DYING, -1);
    if (all_off && (cluster_has (c, S_OFF, -1)))
      HEGEL_ASSERT (!hisi_snoop_on (c), "step %d: cluster %u fully off but snoop filter on",
                    step, c);
  }
  for (l = 0; l < ncpu; l++) {
    core = CORE_RESET_STATUS (lc_cpu[l]);
    if (st[l] == S_ON)
      HEGEL_ASSERT (!(*hisi_status (lc_cluster[l]) & core), "step %d: ON cpu %d in reset",
                    step, l);
    if (st[l] == S_OFF)
      HEGEL_ASSERT (*hisi_status (lc_cluster[l]) & core, "step %d: OFF cpu %d out of reset",
                    step, l);
  }
}

static void test_hotplug_model (hegel_testcase *tc)
{
  int slots[NSLOTS], i, j, tmp, nsteps, step, op, l, r, parked, last_man;
  unsigned long ipis;
  char note[200];

  for (i = 0; i < NSLOTS; i++)
    slots[i] = i;
  ncpu = HEGEL_DRAW_INT (1, NSLOTS);
  for (i = 0; i < ncpu; i++) {
    j = HEGEL_DRAW_INT (i, NSLOTS - 1);
    tmp = slots[i]; slots[i] = slots[j]; slots[j] = tmp;
    lc_cluster[i] = (unsigned int) slots[i] / HIP04_MAX_CPUS_PER_CLUSTER;
    lc_cpu[i] = (unsigned int) slots[i] % HIP04_MAX_CPUS_PER_CLUSTER;
    hisi_logical_map[i] = hisi_mpidr (lc_cluster[i], lc_cpu[i]);
    st[i] = S_OFF;
  }
  hisi_boot_mpidr = hisi_logical_map[0];
  hisi_hw_power_on_reset ();
  hisi_dt_all_ok ();
  HEGEL_ASSERT (hip04_smp_init () == 0, "init failed");
  st[0] = S_ON;
  check_invariants (tc, 0);

  nsteps = HEGEL_DRAW_INT (1, 60);
  for (step = 1; step <= nsteps; step++) {
    op = HEGEL_DRAW_INT (0, 5);
    l = HEGEL_DRAW_INT (0, ncpu - 1);
    snprintf (note, sizeof note, "step %d: op %d on cpu %d (cluster %u cpu %u, %s)", step, op, l,
              lc_cluster[l], lc_cpu[l], st_name[st[l]]);
    hegel_note (tc, note);
    hisi_spin = 0;
    switch (op) {
    case 0: /* boot */
      if (st[l] != S_OFF)
        continue;
      ipis = hisi_ipis[l];
      r = hip04_boot_secondary ((unsigned int) l, NULL);
      HEGEL_ASSERT (r == 0, "boot of cpu %d returned %d", l, r);
      HEGEL_ASSERT (hisi_ipis[l] == ipis + 1, "boot of cpu %d sent %lu IPIs", l,
                    hisi_ipis[l] - ipis);
      st[l] = S_ON;
      break;
    case 1: /* die */
      if (st[l] != S_ON)
        continue;
      last_man = !cluster_has (lc_cluster[l], S_ON, l);
      parked = hisi_call_die ((unsigned int) l);
      HEGEL_ASSERT (parked, "cpu_die of cpu %d returned instead of parking", l);
      HEGEL_ASSERT (hisi_wfi_with_lock == 0, "cpu %d parked in wfi holding a lock", l);
      HEGEL_ASSERT (hisi_flush_level != NULL, "cpu %d parked without a coherency exit", l);
      HEGEL_ASSERT (!strcmp (hisi_flush_level, last_man ? "all" : "louis"),
                    "cpu %d (last_man=%d) flushed '%s'", l, last_man, hisi_flush_level);
      st[l] = S_DYING;
      break;
    case 2: /* kill */
    case 3:
      if (st[l] == S_DYING) {
        r = hip04_cpu_kill ((unsigned int) l);
        HEGEL_ASSERT (r == 1, "kill of dying cpu %d returned %d", l, r);
        st[l] = S_OFF;
      } else if (st[l] == S_ON) {
        r = hip04_cpu_kill ((unsigned int) l);
        HEGEL_ASSERT (r == 0, "kill of running cpu %d returned %d", l, r);
      } else {
        continue;
      }
      break;
    case 4: /* boot request racing ahead of the CPU's own die */
      if (st[l] != S_ON)
        continue;
      ipis = hisi_ipis[l];
      r = hip04_boot_secondary ((unsigned int) l, NULL);
      HEGEL_ASSERT (r == 0, "racing boot of cpu %d returned %d", l, r);
      HEGEL_ASSERT (hip04_cpu_table[lc_cluster[l]][lc_cpu[l]] == 2, "racing boot: slot %d",
                    hip04_cpu_table[lc_cluster[l]][lc_cpu[l]]);
      HEGEL_ASSERT (hisi_ipis[l] == ipis, "racing boot sent an IPI to a running cpu");
      parked = hisi_call_die ((unsigned int) l);
      HEGEL_ASSERT (!parked, "cpu_die after a racing boot parked cpu %d", l);
      HEGEL_ASSERT (hisi_flush_level == NULL, "cpu_die after a racing boot flushed caches");
      break;
    case 5: { /* out-of-range mpidr */
      unsigned int bc = (unsigned int) HEGEL_DRAW_INT (0, 8);
      unsigned int bp = (unsigned int) HEGEL_DRAW_INT (bc < HIP04_MAX_CLUSTERS ? 4 : 0, 8);
      int before[HIP04_MAX_CLUSTERS][HIP04_MAX_CPUS_PER_CLUSTER];
      memcpy (before, hip04_cpu_table, sizeof before);
      hisi_logical_map[NSLOTS] = hisi_mpidr (bc, bp);
      r = hip04_boot_secondary (NSLOTS, NULL);
      HEGEL_ASSERT (r == -EINVAL, "boot of (cluster %u, cpu %u) returned %d", bc, bp, r);
      HEGEL_ASSERT (!memcmp (before, hip04_cpu_table, sizeof before), "table changed on -EINVAL");
      break;
    }
    }
    check_invariants (tc, step);
  }
}

int main (void)
{
  hegel_run_test_n (test_hotplug_model, 1500);
  return 0;
}
