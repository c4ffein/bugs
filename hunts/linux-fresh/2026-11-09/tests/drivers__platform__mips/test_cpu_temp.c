/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* loongson3_cpu_temp (drivers/platform/mips/cpu_hwmon.c): the raw sensor
** register -> millidegrees conversion, per CPU revision.  Properties:
**   1. the result depends only on PRId's revision byte (PRID_REV_MASK),
**      never on the implementation/company bits above it;
**   2. it is a whole number of degrees (a multiple of 1000) inside the
**      physical range each formula can produce;
**   3. it is monotone in the sensor field the revision reads;
**   4. in CSR mode it is (CSR & 0xff) * 1000 and never touches the
**      per-package chip temperature register;
**   5. the Loongson-3A R1 sensor reads 0..255 degrees, as the comment says. */
#include "hegel_c.h"
#include "cpu_hwmon.c"

static const u32 known_revs[] = {
  PRID_REV_LOONGSON3A_R1, PRID_REV_LOONGSON3B_R1, PRID_REV_LOONGSON3B_R2,
  PRID_REV_LOONGSON3A_R2_0, PRID_REV_LOONGSON3A_R3_0, PRID_REV_LOONGSON3A_R2_1,
  PRID_REV_LOONGSON3A_R3_1,
};
#define N_KNOWN (int)(sizeof known_revs / sizeof known_revs[0])

/* A revision: one of the known ones, or any byte (the default branch). */
static u32 draw_rev (hegel_testcase *tc)
{
  if (HEGEL_DRAW_BOOL ())
    return known_revs[hegel_draw_int (tc, 0, N_KNOWN - 1)];
  return (u32)hegel_draw_int (tc, 0, 0xff);
}

static int is_r1 (u32 rev) { return rev == PRID_REV_LOONGSON3A_R1; }
static int is_r2 (u32 rev)
{
  return rev == PRID_REV_LOONGSON3B_R1 || rev == PRID_REV_LOONGSON3B_R2
      || rev == PRID_REV_LOONGSON3A_R2_0 || rev == PRID_REV_LOONGSON3A_R2_1;
}

/* The sensor field a revision's formula reads. */
static u32 sensor_field (u32 rev, u32 raw)
{
  if (is_r1 (rev) || is_r2 (rev))
    return (raw >> 8) & 0xff;
  return raw & 0xffff;
}

static int temp_of (int cpu, u32 prid, u32 raw)
{
  kshim_prid = prid;
  kshim_chip_sensor[cpu] = raw;
  return loongson3_cpu_temp (cpu);
}

static void setup_chip (int cpu)
{
  csr_temp_enable = 0;
  for (int i = 0; i < MAX_PACKAGES; i++)
    loongson_chiptemp[i] = (u64)(uintptr_t)&kshim_chip_sensor[i];
  (void)cpu;
}

static void test_rev_byte_only (hegel_testcase *tc)
{
  int cpu = hegel_draw_int (tc, 0, MAX_PACKAGES - 1);
  u32 rev = draw_rev (tc);
  u32 hi1 = (u32)hegel_draw_i64 (tc, 0, 0xffffff);
  u32 hi2 = (u32)hegel_draw_i64 (tc, 0, 0xffffff);
  u32 raw = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  char buf[128];
  snprintf (buf, sizeof buf, "cpu=%d rev=0x%02x hi1=0x%06x hi2=0x%06x raw=0x%08x",
            cpu, rev, hi1, hi2, raw);
  hegel_note (tc, buf);
  setup_chip (cpu);
  int a = temp_of (cpu, (hi1 << 8) | rev, raw);
  int b = temp_of (cpu, (hi2 << 8) | rev, raw);
  HEGEL_ASSERT (a == b, "temperature depends on PRId bits above the revision: %d vs %d", a, b);
}

static void test_range_and_units (hegel_testcase *tc)
{
  int cpu = hegel_draw_int (tc, 0, MAX_PACKAGES - 1);
  u32 rev = draw_rev (tc);
  u32 raw = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  char buf[96];
  snprintf (buf, sizeof buf, "cpu=%d rev=0x%02x raw=0x%08x", cpu, rev, raw);
  hegel_note (tc, buf);
  setup_chip (cpu);
  int t = temp_of (cpu, rev, raw);
  int lo, hi;
  if (is_r1 (rev))      { lo = 0;       hi = 255000; }
  else if (is_r2 (rev)) { lo = -100000; hi = 155000; }
  else                  { lo = -273000; hi = (int)((0xffffu * 731u / 0x4000u) - 273) * 1000; }
  HEGEL_ASSERT (t % 1000 == 0, "not whole degrees: %d", t);
  HEGEL_ASSERT (t >= lo && t <= hi, "temperature %d outside [%d, %d]", t, lo, hi);
}

static void test_monotone (hegel_testcase *tc)
{
  int cpu = hegel_draw_int (tc, 0, MAX_PACKAGES - 1);
  u32 rev = draw_rev (tc);
  u32 a = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 b = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  char buf[96];
  snprintf (buf, sizeof buf, "rev=0x%02x a=0x%08x b=0x%08x", rev, a, b);
  hegel_note (tc, buf);
  setup_chip (cpu);
  u32 fa = sensor_field (rev, a), fb = sensor_field (rev, b);
  int ta = temp_of (cpu, rev, a), tb = temp_of (cpu, rev, b);
  if (fa <= fb)
    HEGEL_ASSERT (ta <= tb, "field %u -> %d but field %u -> %d", fa, ta, fb, tb);
  else
    HEGEL_ASSERT (ta >= tb, "field %u -> %d but field %u -> %d", fa, ta, fb, tb);
  /* Bits outside the field never matter. */
  u32 other = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 mask = (is_r1 (rev) || is_r2 (rev)) ? 0xff00u : 0xffffu;
  u32 a2 = (a & mask) | (other & ~mask);
  int ta2 = temp_of (cpu, rev, a2);
  HEGEL_ASSERT (ta2 == ta, "bits outside the sensor field changed the result: %d vs %d", ta, ta2);
}

static void test_csr_mode (hegel_testcase *tc)
{
  int cpu = hegel_draw_int (tc, 0, MAX_PACKAGES - 1);
  u32 csr = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 prid = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  char buf[96];
  snprintf (buf, sizeof buf, "cpu=%d csr=0x%08x prid=0x%08x", cpu, csr, prid);
  hegel_note (tc, buf);
  csr_temp_enable = 1;
  /* No chip register mapped: touching it would crash. */
  for (int i = 0; i < MAX_PACKAGES; i++)
    loongson_chiptemp[i] = 0;
  kshim_csr_cputemp = csr;
  kshim_prid = prid;
  int t = loongson3_cpu_temp (cpu);
  HEGEL_ASSERT (t == (int)(csr & 0xff) * 1000, "CSR mode: %d, expected %d",
                t, (int)(csr & 0xff) * 1000);
  HEGEL_ASSERT (kshim_csr_bad_reads == 0, "read an unexpected CSR");
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_rev_byte_only, 1000);
  rc |= hegel_run_test_result_n (test_range_and_units, 1000);
  rc |= hegel_run_test_result_n (test_monotone, 1000);
  rc |= hegel_run_test_result_n (test_csr_mode, 500);
  return rc;
}
