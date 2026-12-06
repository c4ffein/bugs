/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Included right after arch/arm/mach-hisi/platmcpm.c: the hardware model
** (reset-status register behaviour), the wfi()/flush hooks and helpers the
** tests share.  Uses platmcpm.c's own register macros.
*/
#ifndef HISI_MODEL_H
#define HISI_MODEL_H

#undef asm
#undef volatile

/* Bits 0..13 of SC_CPU_RESET_REQ/_DREQ have the same positions as the
** matching reset-status bits of SC_CPU_RESET_STATUS (core 0..3, neon 4..7,
** L2 8, core debug 9..12, cluster debug 13). */
#define HISI_RESET_MASK 0x3fffu

static u32 *hisi_status (unsigned int cluster)
{
  return &hisi_sysctrl_mem[SC_CPU_RESET_STATUS (cluster) / 4];
}

/* REQ write: the written blocks enter reset.  DREQ write: they leave reset;
** a core leaving reset is no longer in WFI. */
static void writel_relaxed (u32 val, void *addr)
{
  uintptr_t base = (uintptr_t) hisi_sysctrl_mem, a = (uintptr_t) addr;
  unsigned int c, cpu;

  hisi_mmio_writes++;
  *(u32 *) addr = val;
  if (a < base || a >= base + sizeof hisi_sysctrl_mem)
    return;
  for (c = 0; c < HIP04_MAX_CLUSTERS; c++) {
    if (a - base == SC_CPU_RESET_REQ (c)) {
      *hisi_status (c) |= val & HISI_RESET_MASK;
    } else if (a - base == SC_CPU_RESET_DREQ (c)) {
      *hisi_status (c) &= ~(val & HISI_RESET_MASK);
      for (cpu = 0; cpu < HIP04_MAX_CPUS_PER_CLUSTER; cpu++)
        if (val & CORE_RESET_BIT (cpu))
          *hisi_status (c) &= ~(u32) CORE_WFI_STATUS (cpu);
    }
  }
}

/* Every block of every cluster in reset, except the boot CPU (given by
** hisi_boot_mpidr, when in range) and its cluster-level blocks. */
static void hisi_hw_power_on_reset (void)
{
  unsigned int c, bc = MPIDR_AFFINITY_LEVEL (hisi_boot_mpidr, 1);
  unsigned int bp = MPIDR_AFFINITY_LEVEL (hisi_boot_mpidr, 0);

  for (c = 0; c < HIP04_MAX_CLUSTERS; c++)
    *hisi_status (c) = HISI_RESET_MASK;
  if (bc < HIP04_MAX_CLUSTERS && bp < HIP04_MAX_CPUS_PER_CLUSTER)
    *hisi_status (bc) &= ~(u32) (CORE_RESET_STATUS (bp) | NEON_RESET_STATUS (bp)
                                 | CORE_DEBUG_RESET_STATUS (bp) | CLUSTER_L2_RESET_STATUS
                                 | CLUSTER_DEBUG_RESET_STATUS);
}

/* A device tree where every step of hip04_smp_init succeeds. */
static void hisi_dt_all_ok (void)
{
  memset (&hisi_cfg, 0, sizeof hisi_cfg);
  hisi_cfg.has_bootwrapper = hisi_cfg.has_sctl = hisi_cfg.has_fab = true;
  hisi_cfg.ioremap_ok = hisi_cfg.sctl_iomap_ok = hisi_cfg.fab_iomap_ok = true;
  hisi_cfg.boot_method[0] = 0x10c00000u;
  hisi_cfg.boot_method[1] = 0x10000u;
  hisi_cfg.boot_method[2] = 0xe0000100u;
  hisi_cfg.boot_method[3] = 0x1000u;
  hisi_cfg.fab_phys = 0xe302a000u;
}

/* ---- dying CPU ---- */
static jmp_buf hisi_die_env;
static unsigned int hisi_dying_lcpu;
static int hisi_wfi_with_lock;

static void hisi_flush (const char *level)
{
  if (hisi_locks_held)
    hegel_fail_with_origin ("hisi_model: coherency exit under lock",
                            "v7_exit_coherency_flush called with boot_lock held");
  hisi_flush_level = level;
}

__attribute__((noreturn)) static void hisi_wfi (void)
{
  u32 mpidr = cpu_logical_map (hisi_dying_lcpu);
  unsigned int cpu = MPIDR_AFFINITY_LEVEL (mpidr, 0);
  unsigned int cluster = MPIDR_AFFINITY_LEVEL (mpidr, 1);

  hisi_wfi_with_lock = hisi_locks_held;
  if (cluster < HIP04_MAX_CLUSTERS && cpu < HIP04_MAX_CPUS_PER_CLUSTER)
    *hisi_status (cluster) |= CORE_WFI_STATUS (cpu);
  longjmp (hisi_die_env, 1);
}

/* Runs hip04_cpu_die on logical CPU l.  Returns 1 if the CPU parked in
** wfi() (the normal end of a hot-unplug), 0 if hip04_cpu_die returned. */
static int hisi_call_die (unsigned int l)
{
  hisi_dying_lcpu = l;
  hisi_flush_level = NULL;
  hisi_wfi_with_lock = 0;
  if (setjmp (hisi_die_env) == 0) {
    hip04_cpu_die (l);
    return 0;
  }
  return 1;
}

static int hisi_snoop_on (unsigned int cluster)
{
  return (hisi_fabric_mem[FAB_SF_MODE / 4] >> cluster) & 1;
}

static u32 hisi_mpidr (unsigned int cluster, unsigned int cpu)
{
  return (cluster << MPIDR_LEVEL_BITS) | cpu;
}

#endif /* HISI_MODEL_H */
