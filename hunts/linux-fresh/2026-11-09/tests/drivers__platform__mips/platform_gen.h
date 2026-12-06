/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Generator for the Loongson-64 platform state cpu_hwmon.c reads at init:
** loongson_sysconf (nr_cpus, cores_per_package), loongson_chiptemp[] and the
** CSR temperature feature.  It models what arch/mips/loongson64/env.c sets
** per firmware cputype (cores per package; chip temperature registers only
** for 3A/3B) and its nr_cpus fallback (firmware 0 or > NR_CPUS -> NR_CPUS),
** with NR_CPUS drawn among the Kconfig choices (MACH_LOONGSON64 defaults to
** 64, loongson3_defconfig sets 16).  Include after cpu_hwmon.c. */
#ifndef PLATFORM_GEN_H
#define PLATFORM_GEN_H

typedef struct {
  enum loongson_cpu_type cputype;
  int cores_per_package;
  int has_chiptemp;          /* env.c filled loongson_chiptemp[0..3] */
  int nr_cpus_kconfig;       /* CONFIG_NR_CPUS */
  u32 fw_nr_cpus;            /* what the firmware reported */
  u32 nr_cpus;               /* after env.c's fallback */
  int has_csr, csr_temp_feature;
} platform;

enum { NRCPU_CONSISTENT, NRCPU_FALLBACK, NRCPU_ANY };

/* mode: NRCPU_CONSISTENT = firmware nr_cpus between 1 and what MAX_PACKAGES
** packages of this cputype hold (and <= NR_CPUS); NRCPU_FALLBACK = firmware
** reports 0 or more than NR_CPUS, so env.c substitutes NR_CPUS; NRCPU_ANY =
** either. */
static void gen_platform (hegel_testcase *tc, platform *p, int mode)
{
  static const enum loongson_cpu_type types[] = {
    Legacy_3A, Loongson_3A, Legacy_3B, Loongson_3B, Legacy_2K, Loongson_2K,
    Legacy_2E, Loongson_1B,
  };
  static const int nr_cpus_choices[] = { 16, 64, 4, 8, 32 };
  memset (p, 0, sizeof *p);
  p->cputype = types[hegel_draw_int (tc, 0, (int)(sizeof types / sizeof types[0]) - 1)];
  switch (p->cputype) {
  case Legacy_2K: case Loongson_2K: p->cores_per_package = 2; break;
  case Legacy_3A: case Loongson_3A: p->cores_per_package = 4; p->has_chiptemp = 1; break;
  case Legacy_3B: case Loongson_3B: p->cores_per_package = 8; p->has_chiptemp = 1; break;
  default: p->cores_per_package = 1; break;
  }
  p->nr_cpus_kconfig = nr_cpus_choices[hegel_draw_int (tc, 0, 4)];
  if (mode == NRCPU_ANY)
    mode = HEGEL_DRAW_BOOL () ? NRCPU_FALLBACK : NRCPU_CONSISTENT;
  if (mode == NRCPU_CONSISTENT) {
    int hw_max = MAX_PACKAGES * p->cores_per_package;
    int max = hw_max < p->nr_cpus_kconfig ? hw_max : p->nr_cpus_kconfig;
    p->fw_nr_cpus = (u32)hegel_draw_int (tc, 1, max);
  } else {
    p->fw_nr_cpus = HEGEL_DRAW_BOOL () ? 0
      : (u32)hegel_draw_int (tc, p->nr_cpus_kconfig + 1, 1024);
  }
  p->nr_cpus = p->fw_nr_cpus;
  if (p->fw_nr_cpus > (u32)p->nr_cpus_kconfig || p->fw_nr_cpus == 0)
    p->nr_cpus = (u32)p->nr_cpus_kconfig;
  p->has_csr = HEGEL_DRAW_BOOL ();
  p->csr_temp_feature = p->has_csr ? HEGEL_DRAW_BOOL () : 0;
}

/* Install the platform into the shim globals; sensor registers get drawn
** raw values. */
static void install_platform (hegel_testcase *tc, const platform *p)
{
  loongson_sysconf.cputype = p->cputype;
  loongson_sysconf.cores_per_package = p->cores_per_package;
  loongson_sysconf.nr_cpus = p->nr_cpus;
  for (int i = 0; i < MAX_PACKAGES; i++) {
    loongson_chiptemp[i] = p->has_chiptemp ? (u64)(uintptr_t)&kshim_chip_sensor[i] : 0;
    kshim_chip_sensor[i] = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  }
  kshim_has_csr = p->has_csr;
  kshim_csr_features = p->csr_temp_feature ? (u32)LOONGSON_CSRF_TEMP : 0;
  kshim_csr_cputemp = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  kshim_prid = (u32)hegel_draw_int (tc, 0, 0xff);
}

static void note_platform (hegel_testcase *tc, const platform *p)
{
  char buf[200];
  snprintf (buf, sizeof buf,
            "cputype=0x%x cores/pkg=%d chiptemp=%d NR_CPUS=%d fw_nr_cpus=%u nr_cpus=%u "
            "csr=%d csr_temp=%d prid_rev=0x%02x",
            (unsigned)p->cputype, p->cores_per_package, p->has_chiptemp, p->nr_cpus_kconfig,
            p->fw_nr_cpus, p->nr_cpus, p->has_csr, p->csr_temp_feature, kshim_prid);
  hegel_note (tc, buf);
}

#endif /* PLATFORM_GEN_H */
