/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** hip04_smp_init (arch/arm/mach-hisi/platmcpm.c) under fault injection.
**
** Every step that can fail (DT nodes, the boot-method property, memblock,
** ioremap, the two of_iomap, of_address_to_resource, the boot CPU's mpidr
** being in range) is drawn to succeed or fail.  Properties:
**   - ret == 0 iff every step succeeded;
**   - on failure: nothing stays mapped, the memblock reservation is gone,
**     no smp ops were installed, no CPU table entry is set;
**   - on success: the relocation window is unmapped again, sysctrl and the
**     fabric stay mapped, the reservation stays, the ops are installed, the
**     relocation words are (bootwrapper pa, 0xa5a5a5a5, secondary_startup pa,
**     0), the boot CPU's table slot is 1 (all others 0), its cluster's
**     snoop-filter bit is on and fabric_phys_addr is the fabric's start.
*/
#include "hisi_shim.h"
#include "arch/arm/mach-hisi/platmcpm.c"
#include "hisi_model.h"

static void test_init_unwind (hegel_testcase *tc)
{
  char note[256];
  unsigned int bc, bp, c, p;
  int ok_all, ret, set;

  memset (&hisi_cfg, 0, sizeof hisi_cfg);
  hisi_cfg.has_bootwrapper = HEGEL_DRAW_INT (0, 7) != 0;
  hisi_cfg.boot_method_err = HEGEL_DRAW_INT (0, 7) == 0 ? -EINVAL : 0;
  hisi_cfg.has_sctl = HEGEL_DRAW_INT (0, 7) != 0;
  hisi_cfg.has_fab = HEGEL_DRAW_INT (0, 7) != 0;
  hisi_cfg.memblock_err = HEGEL_DRAW_INT (0, 7) == 0 ? -ENOMEM : 0;
  hisi_cfg.ioremap_ok = HEGEL_DRAW_INT (0, 7) != 0;
  hisi_cfg.sctl_iomap_ok = HEGEL_DRAW_INT (0, 7) != 0;
  hisi_cfg.fab_res_err = HEGEL_DRAW_INT (0, 7) == 0 ? -EINVAL : 0;
  hisi_cfg.fab_iomap_ok = HEGEL_DRAW_INT (0, 7) != 0;
  for (c = 0; c < 4; c++)
    hisi_cfg.boot_method[c] = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  hisi_cfg.fab_phys = hegel_draw_u64 (tc, 0, UINT32_MAX);
  /* Boot CPU: mostly in range, sometimes not. */
  bc = (unsigned int) HEGEL_DRAW_INT (0, 5);
  bp = (unsigned int) HEGEL_DRAW_INT (0, 5);
  hisi_boot_mpidr = hisi_mpidr (bc, bp);
  hisi_hw_power_on_reset ();
  hisi_fabric_mem[FAB_SF_MODE / 4] = 0;

  ok_all = hisi_cfg.has_bootwrapper && !hisi_cfg.boot_method_err && hisi_cfg.has_sctl
           && hisi_cfg.has_fab && !hisi_cfg.memblock_err && hisi_cfg.ioremap_ok
           && hisi_cfg.sctl_iomap_ok && !hisi_cfg.fab_res_err && hisi_cfg.fab_iomap_ok
           && bc < HIP04_MAX_CLUSTERS && bp < HIP04_MAX_CPUS_PER_CLUSTER;

  snprintf (note, sizeof note,
            "cfg: boot=%d bm_err=%d sctl=%d fab=%d mb_err=%d ioremap=%d sctl_map=%d "
            "res_err=%d fab_map=%d boot_cpu=(cluster %u, cpu %u)",
            hisi_cfg.has_bootwrapper, hisi_cfg.boot_method_err, hisi_cfg.has_sctl,
            hisi_cfg.has_fab, hisi_cfg.memblock_err, hisi_cfg.ioremap_ok,
            hisi_cfg.sctl_iomap_ok, hisi_cfg.fab_res_err, hisi_cfg.fab_iomap_ok, bc, bp);
  hegel_note (tc, note);

  ret = hip04_smp_init ();

  HEGEL_ASSERT (hisi_locks_held == 0, "lock held after init");
  HEGEL_ASSERT ((ret == 0) == ok_all, "ret=%d but every step succeeded=%d", ret, ok_all);
  HEGEL_ASSERT (hisi_mapped[HISI_MAP_RELOC] == 0,
                "relocation window still mapped (%d) after init, ret=%d",
                hisi_mapped[HISI_MAP_RELOC], ret);

  if (ret != 0) {
    HEGEL_ASSERT (hisi_mapped[HISI_MAP_SCTL] == 0, "sysctrl still mapped after failed init");
    HEGEL_ASSERT (hisi_mapped[HISI_MAP_FAB] == 0, "fabric still mapped after failed init");
    HEGEL_ASSERT (hisi_reserved == 0, "memblock reservation leaked (%d) after failed init",
                  hisi_reserved);
    HEGEL_ASSERT (hisi_ops == NULL, "smp ops installed although init failed");
    for (c = 0; c < HIP04_MAX_CLUSTERS; c++)
      for (p = 0; p < HIP04_MAX_CPUS_PER_CLUSTER; p++)
        HEGEL_ASSERT (hip04_cpu_table[c][p] == 0, "cpu table [%u][%u]=%d after failed init",
                      c, p, hip04_cpu_table[c][p]);
    return;
  }

  HEGEL_ASSERT (hisi_mapped[HISI_MAP_SCTL] == 1, "sysctrl mapped %d times after init",
                hisi_mapped[HISI_MAP_SCTL]);
  HEGEL_ASSERT (hisi_mapped[HISI_MAP_FAB] == 1, "fabric mapped %d times after init",
                hisi_mapped[HISI_MAP_FAB]);
  HEGEL_ASSERT (hisi_reserved == 1, "memblock reservation count %d after init", hisi_reserved);
  HEGEL_ASSERT (hisi_ops != NULL && hisi_ops->smp_boot_secondary == hip04_boot_secondary
                && hisi_ops->cpu_die == hip04_cpu_die && hisi_ops->cpu_kill == hip04_cpu_kill,
                "smp ops not installed as expected");
  HEGEL_ASSERT (hisi_reloc_mem[0] == hisi_cfg.boot_method[0], "reloc[0]=%#x, want %#x",
                hisi_reloc_mem[0], hisi_cfg.boot_method[0]);
  HEGEL_ASSERT (hisi_reloc_mem[1] == 0xa5a5a5a5u, "reloc magic %#x", hisi_reloc_mem[1]);
  HEGEL_ASSERT (hisi_reloc_mem[2] == HISI_SECONDARY_STARTUP_PA, "reloc entry %#x",
                hisi_reloc_mem[2]);
  HEGEL_ASSERT (hisi_reloc_mem[3] == 0, "reloc[3]=%#x", hisi_reloc_mem[3]);
  HEGEL_ASSERT (fabric_phys_addr == (u32) hisi_cfg.fab_phys, "fabric_phys_addr %#x, want %#x",
                fabric_phys_addr, (u32) hisi_cfg.fab_phys);
  for (c = 0; c < HIP04_MAX_CLUSTERS; c++)
    for (p = 0; p < HIP04_MAX_CPUS_PER_CLUSTER; p++) {
      set = (c == bc && p == bp);
      HEGEL_ASSERT (hip04_cpu_table[c][p] == set, "cpu table [%u][%u]=%d, want %d",
                    c, p, hip04_cpu_table[c][p], set);
    }
  for (c = 0; c < HIP04_MAX_CLUSTERS; c++)
    HEGEL_ASSERT (hisi_snoop_on (c) == (c == bc), "snoop bit of cluster %u is %d (boot cluster %u)",
                  c, hisi_snoop_on (c), bc);
}

int main (void)
{
  hegel_run_test_n (test_init_unwind, 1000);
  return 0;
}
