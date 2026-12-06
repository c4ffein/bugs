/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** hip04_smp_init (arch/arm/mach-hisi/platmcpm.c): device-node reference
** balance.  of_find_compatible_node() returns its node with the refcount
** raised; the caller owns that reference and must of_node_put() it once
** done (include/linux/of.h kernel-doc).  hip04_smp_init looks up three nodes
** (bootwrapper, sysctrl, fabric) and only uses them during init.
**
** Property: after hip04_smp_init returns, success or failure, every node's
** refcount is back to where it started (0).
**
** Reading the code, no of_node_put() appears in hip04_smp_init on any path,
** so this is expected red on the first case that finds a node.  Kept apart
** from test_hip04_init_unwind.c so that leak does not mask other findings.
*/
#include "hisi_shim.h"
#include "arch/arm/mach-hisi/platmcpm.c"
#include "hisi_model.h"

static void test_init_of_node_refs (hegel_testcase *tc)
{
  char note[200];
  int ret;

  hisi_dt_all_ok ();
  hisi_cfg.has_bootwrapper = HEGEL_DRAW_INT (0, 3) != 0;
  hisi_cfg.boot_method_err = HEGEL_DRAW_INT (0, 3) == 0 ? -EINVAL : 0;
  hisi_cfg.has_sctl = HEGEL_DRAW_INT (0, 3) != 0;
  hisi_cfg.has_fab = HEGEL_DRAW_INT (0, 3) != 0;
  hisi_cfg.ioremap_ok = HEGEL_DRAW_INT (0, 3) != 0;
  hisi_cfg.fab_iomap_ok = HEGEL_DRAW_INT (0, 3) != 0;
  hisi_boot_mpidr = hisi_mpidr ((unsigned int) HEGEL_DRAW_INT (0, 3),
                                (unsigned int) HEGEL_DRAW_INT (0, 3));
  hisi_hw_power_on_reset ();

  ret = hip04_smp_init ();
  snprintf (note, sizeof note, "ret=%d refcounts: bootwrapper=%d sysctrl=%d fabric=%d", ret,
            hisi_np_boot.refcount, hisi_np_sctl.refcount, hisi_np_fab.refcount);
  hegel_note (tc, note);

  HEGEL_ASSERT (hisi_np_boot.refcount == 0, "bootwrapper node reference leaked (refcount %d)",
                hisi_np_boot.refcount);
  HEGEL_ASSERT (hisi_np_sctl.refcount == 0, "sysctrl node reference leaked (refcount %d)",
                hisi_np_sctl.refcount);
  HEGEL_ASSERT (hisi_np_fab.refcount == 0, "fabric node reference leaked (refcount %d)",
                hisi_np_fab.refcount);
}

int main (void)
{
  hegel_run_test_n (test_init_of_node_refs, 500);
  return 0;
}
