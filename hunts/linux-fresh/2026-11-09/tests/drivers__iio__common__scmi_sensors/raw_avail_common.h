/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared body of the test_raw_available_* tests: the in_accel_raw_available
** attribute (scmi_iio_get_raw_available) prints "[min resolution max]" with
** the resolution in raw units: resolution * 10^(exponent - scale).  The
** protocol fields: resolution 27 bits, exponent and scale 5-bit signed. */
#ifndef RAW_AVAIL_COMMON_H
#define RAW_AVAIL_COMMON_H
#include "scmi_harness.h"

/* Is the decimal string s exactly res * 10^k (k may be negative)?  Leading
** zeros, and trailing zeros in a fraction, are fine; anything else is not. */
static bool decimal_equals (const char *s, u64 res, int k)
{
  u64 ip = 0;
  const char *p = s;
  if (*p < '0' || *p > '9') return false;
  for (; *p >= '0' && *p <= '9'; p++) {
    if (ip > (UINT64_MAX - 9) / 10) return false;
    ip = ip * 10 + (u64) (*p - '0');
  }
  char frac[64] = "";
  int fl = 0;
  if (*p == '.') {
    p++;
    for (; *p >= '0' && *p <= '9' && fl < 63; p++) frac[fl++] = *p;
    frac[fl] = 0;
  }
  if (*p) return false;
  while (fl > 0 && frac[fl - 1] == '0') frac[--fl] = 0;   /* 1.50 == 1.5 */
  if (k >= 0) {
    if (fl != 0) return false;
    if (k > 19 || (res != 0 && pow10_u64[k] > UINT64_MAX / res)) return false;
    return ip == res * pow10_u64[k];
  }
  int m = -k;                          /* res / 10^m */
  if (m > 19) {                        /* res < 10^19 <= 10^m: 0.000..res */
    if (ip != 0 || fl > m) return false;
    char want[64];
    int n = snprintf (want, sizeof want, "%0*llu", m, (unsigned long long) res);
    while (n > 0 && want[n - 1] == '0') want[--n] = 0;
    return strcmp (want, frac) == 0 || (res == 0 && fl == 0);
  }
  if (fl > m) return false;
  u64 f = 0;
  for (int i = 0; i < m; i++) f = f * 10 + (u64) (i < fl ? frac[i] - '0' : 0);
  return ip == res / pow10_u64[m] && f == res % pow10_u64[m];
}

static void check_raw_available (hegel_testcase *tc, int scale, int exponent, u32 res)
{
  struct scmi_sensor_info *info = harness_info (tc, false);
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++) {
    info->axis[i].scale = scale;
    info->axis[i].extended_attrs = true;
    info->axis[i].resolution = res;
    info->axis[i].exponent = exponent;
  }
  s64 mn = hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
  s64 mx = hegel_draw_i64 (tc, mn, INT64_MAX);
  info->axis[0].attrs.min_range = mn;
  info->axis[0].attrs.max_range = mx;
  struct iio_dev *d = harness_dev (info);

  char msg[160];
  snprintf (msg, sizeof msg, "resolution=%u exponent=%d scale=%d (raw = res * 10^%d)",
            res, exponent, scale, exponent - scale);
  hegel_note (tc, msg);
  char *buf = hegel_alloc (tc, KSHIM_PAGE_SIZE);
  ssize_t len = scmi_iio_get_raw_available (d, 0, &harness_chan0, buf);
  snprintf (msg, sizeof msg, "printed: %s", buf);
  hegel_note (tc, msg);
  HEGEL_ASSERT (len > 0 && (size_t) len == strlen (buf), "len %zd vs strlen %zu", len,
                strlen (buf));
  long long pmn, pmx;
  char mid[128];
  int n = sscanf (buf, "[%lld %127s %lld]", &pmn, mid, &pmx);
  HEGEL_ASSERT (n == 3, "unparseable output '%s'", buf);
  HEGEL_ASSERT (pmn == mn && pmx == mx, "range [%lld %lld], want [%lld %lld]", pmn, pmx,
                (long long) mn, (long long) mx);
  HEGEL_ASSERT (decimal_equals (mid, res, exponent - scale),
                "resolution printed '%s', want %u * 10^%d", mid, res, exponent - scale);
}

#endif
