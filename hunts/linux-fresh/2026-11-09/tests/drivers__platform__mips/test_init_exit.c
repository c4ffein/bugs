/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* cpu_hwmon.c module lifetime, on a drawn platform and a drawn hwmon
** registration result.  Properties:
**   1. registration failing with -E makes init return -E, with no work
**      armed (nothing left to cancel);
**   2. a successful init followed by exit cancels the work once and
**      unregisters exactly the device init registered;
**   3. init's only CSR reads are the feature word (nothing else is
**      touched before a sensor is known), and only when the CPU has CSRs. */
#include "hegel_c.h"
#include "cpu_hwmon.c"
#include "platform_gen.h"

static void test_lifetime (hegel_testcase *tc)
{
  platform p;
  gen_platform (tc, &p, NRCPU_ANY);
  install_platform (tc, &p);
  note_platform (tc, &p);
  int fail = HEGEL_DRAW_BOOL ();
  if (fail)
    kshim_hwmon_err = -(long)hegel_draw_int (tc, 1, MAX_ERRNO);
  int has_sensor = (p.has_csr && p.csr_temp_feature) || p.has_chiptemp;

  int rc = loongson_hwmon_init ();
  HEGEL_ASSERT (kshim_csr_bad_reads == 0, "init read an unexpected CSR");
  HEGEL_ASSERT (p.has_csr || kshim_csr_reads == 0, "init read a CSR on a CPU without CSRs");
  if (!has_sensor) {
    HEGEL_ASSERT (rc == -ENODEV, "no sensor: init returned %d", rc);
    return;
  }
  if (fail) {
    HEGEL_ASSERT (rc == kshim_hwmon_err, "registration failed with %ld, init returned %d",
                  kshim_hwmon_err, rc);
    HEGEL_ASSERT (kshim_sched_count == 0, "work armed although init failed");
    return;
  }
  HEGEL_ASSERT (rc == 0, "init returned %d", rc);
  loongson_hwmon_exit ();
  HEGEL_ASSERT (kshim_cancel_count == 1, "work cancelled %d times", kshim_cancel_count);
  HEGEL_ASSERT (kshim_hwmon_unregistered == 1 && kshim_hwmon_unregistered_dev == &kshim_hwmon_dev,
                "unregistered %d times / wrong device", kshim_hwmon_unregistered);
}

int main (void)
{
  return hegel_run_test_result_n (test_lifetime, 1000);
}
