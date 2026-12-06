/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* cpu_hwmon.c init + its sysfs group, on a drawn platform (platform_gen.h).
** Properties:
**   1. init succeeds iff a sensor exists (CSR temperature feature or a chip
**      temperature register) and registers exactly one attribute group;
**   2. is_visible(attr i) shows i iff the sensor that attribute names
**      (its SENSOR index - 1) is a present package (< nr_cpus/cores) —
**      i.e. the position-based id in is_visible agrees with the index the
**      show() callbacks use;
**   3. every visible attribute is 0444, its name is temp<id+1>_{input,label};
**   4. a visible label reads "CPU <id> Temperature\n", a visible input reads
**      loongson3_cpu_temp(id) — and reading it stays in bounds (ASan);
**   5. a successful init arms the thermal work once, 20 s out. */
#include "hegel_c.h"
#include "cpu_hwmon.c"
#include "platform_gen.h"

static void test_attrs (hegel_testcase *tc)
{
  platform p;
  gen_platform (tc, &p, NRCPU_ANY);
  install_platform (tc, &p);
  note_platform (tc, &p);

  int has_sensor = (p.has_csr && p.csr_temp_feature) || p.has_chiptemp;
  int rc = loongson_hwmon_init ();
  if (!has_sensor) {
    HEGEL_ASSERT (rc == -ENODEV, "no sensor, init returned %d", rc);
    HEGEL_ASSERT (kshim_hwmon_registered == 0, "registered without a sensor");
    HEGEL_ASSERT (kshim_sched_count == 0, "armed work without a sensor");
    return;
  }
  HEGEL_ASSERT (rc == 0, "init returned %d", rc);
  HEGEL_ASSERT (kshim_hwmon_registered == 1, "registered %d times", kshim_hwmon_registered);
  HEGEL_ASSERT (kshim_sched_count == 1 && kshim_sched_last_delay == 20000,
                "work armed %d times, delay %lu", kshim_sched_count, kshim_sched_last_delay);
  HEGEL_ASSERT (kshim_hwmon_groups && kshim_hwmon_groups[0] && !kshim_hwmon_groups[1],
                "expected exactly one attribute group");

  int npkg = (int)(p.nr_cpus / (u32)p.cores_per_package);
  HEGEL_ASSERT (nr_packages == npkg, "nr_packages %d, expected %d", nr_packages, npkg);

  const struct attribute_group *g = kshim_hwmon_groups[0];
  int csr_mode = p.has_csr && p.csr_temp_feature;
  for (int i = 0; g->attrs[i]; i++) {
    struct attribute *a = g->attrs[i];
    struct device_attribute *da = container_of (a, struct device_attribute, attr);
    struct sensor_device_attribute *sa = to_sensor_dev_attr (da);
    int id = sa->index - 1;
    umode_t mode = g->is_visible (NULL, a, i);
    HEGEL_ASSERT ((mode != 0) == (id < npkg),
                  "attr %d (%s, sensor %d): visible=%d with %d packages",
                  i, a->name, id, mode != 0, npkg);
    if (!mode)
      continue;
    HEGEL_ASSERT (mode == 0444, "attr %s mode %o", a->name, mode);
    char want[32];
    int is_label = da->show == cpu_temp_label;
    snprintf (want, sizeof want, "temp%d_%s", id + 1, is_label ? "label" : "input");
    HEGEL_ASSERT (strcmp (a->name, want) == 0, "attr %d named %s, expected %s", i, a->name, want);
    HEGEL_ASSERT (id >= 0 && id < MAX_PACKAGES, "visible sensor id %d out of range", id);

    char buf[4096];
    memset (buf, 0, sizeof buf);
    ssize_t n = da->show (&kshim_hwmon_dev, da, buf);
    HEGEL_ASSERT (n > 0 && (size_t)n == strlen (buf), "show returned %zd for %zu bytes",
                  n, strlen (buf));
    if (is_label) {
      snprintf (want, sizeof want, "CPU %d Temperature\n", id);
      HEGEL_ASSERT (strcmp (buf, want) == 0, "label '%s'", buf);
    } else {
      int expect;
      if (csr_mode)
        expect = (int)(kshim_csr_cputemp & 0xff) * 1000;
      else
        expect = loongson3_cpu_temp (id);
      char wantv[32];
      snprintf (wantv, sizeof wantv, "%d\n", expect);
      HEGEL_ASSERT (strcmp (buf, wantv) == 0, "input '%s', expected '%s'", buf, wantv);
    }
  }
}

int main (void)
{
  return hegel_run_test_result_n (test_attrs, 1000);
}
