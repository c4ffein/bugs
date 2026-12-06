/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* cpu_hwmon.c's thermal watchdog (do_thermal_timer) after a successful init,
** on a drawn platform.  Properties, for one tick:
**   1. it reads only chip temperature registers that exist: every package
**      it walks (0 .. nr_packages-1) has a loongson_chiptemp[] slot (ASan
**      sees a read past the MAX_PACKAGES-entry array);
**   2. it requests an orderly poweroff once per package hotter than 90 C,
**      and never otherwise;
**   3. it re-arms itself exactly once, 5 s out.
** Run twice: platforms whose firmware nr_cpus fits the hardware, then the
** env.c fallback (firmware reports 0 or > NR_CPUS, env.c uses NR_CPUS). */
#include "hegel_c.h"
#include "cpu_hwmon.c"
#include "platform_gen.h"

static void tick (hegel_testcase *tc, int mode)
{
  platform p;
  gen_platform (tc, &p, mode);
  install_platform (tc, &p);
  note_platform (tc, &p);
  int rc = loongson_hwmon_init ();
  hegel_assume (tc, rc == 0);

  int npkg = nr_packages;
  int csr_mode = csr_temp_enable != 0;
  int expect_hot = 0;
  for (int i = 0; i < npkg; i++) {
    int t;
    if (csr_mode)
      t = (int)(kshim_csr_cputemp & 0xff) * 1000;
    else if (i < MAX_PACKAGES)
      t = loongson3_cpu_temp (i);
    else
      t = 0;
    if (t > CPU_THERMAL_THRESHOLD)
      expect_hot++;
  }
  char buf[96];
  snprintf (buf, sizeof buf, "nr_packages=%d csr_mode=%d expected hot=%d",
            npkg, csr_mode, expect_hot);
  hegel_note (tc, buf);

  int sched_before = kshim_sched_count;
  do_thermal_timer (&thermal_work.work);

  HEGEL_ASSERT (csr_mode || npkg <= MAX_PACKAGES,
                "thermal timer walked %d packages; only %d chip temperature registers exist",
                npkg, MAX_PACKAGES);
  HEGEL_ASSERT (kshim_poweroff_count == expect_hot, "poweroff requested %d times, expected %d",
                kshim_poweroff_count, expect_hot);
  HEGEL_ASSERT (kshim_sched_count == sched_before + 1 && kshim_sched_last_delay == 5000,
                "re-armed %d times, delay %lu", kshim_sched_count - sched_before,
                kshim_sched_last_delay);
}

static void test_tick_consistent (hegel_testcase *tc) { tick (tc, NRCPU_CONSISTENT); }
static void test_tick_fallback (hegel_testcase *tc)   { tick (tc, NRCPU_FALLBACK); }

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_tick_consistent, 1000);
  rc |= hegel_run_test_result_n (test_tick_fallback, 1000);
  return rc;
}
