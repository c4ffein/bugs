/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* getdelays: print_delayacct() / format_timespec() contracts.
**
** The source states the version contract: compact needs version >= 11,
** wpcopy >= 13, irq >= 14, *_max / *_min >= 16, *_max_ts >= 17, and
** "always verify version before accessing version-dependent fields".
**
** Properties, for any struct taskstats and any version 1..20:
**   - the COMPACT / WPCOPY / IRQ sections appear exactly from 11 / 13 / 14;
**     the "delay max" column exactly from 16; "delay max timestamp"
**     exactly from 17;
**   - the CPU line carries cpu_count and cpu_delay_total (%15llu);
**   - format_timespec() returns "N/A" for a zero timespec, otherwise a
**     NUL-terminated string shorter than its 32-byte buffer that is "N/A"
**     or the strftime %Y-%m-%dT%H:%M:%S of localtime_r(tv_sec). */
#include "acct_fake.h"
#include "getdelays.c"
#undef main
#undef exit
#undef printf

static int has (const char *s) { return strstr (acct_out, s) != NULL; }

static void test_print (hegel_testcase *tc)
{
  struct taskstats ts;
  char want[40];
  int v;

  acct_draw_taskstats (tc, &ts);
  v = hegel_draw_int (tc, 1, 20);
  ts.version = (uint16_t) v;
  /* keep timestamps printable most of the time */
  if (hegel_draw_int (tc, 0, 1)) {
    struct __kernel_timespec *p;
    for (p = &ts.cpu_delay_max_ts; p <= &ts.irq_delay_max_ts; p++) {
      p->tv_sec = hegel_draw_i64 (tc, 0, 4102444800LL);
      p->tv_nsec = hegel_draw_i64 (tc, 0, 999999999);
    }
  }
  acct_capture = 1;
  acct_out_len = 0;
  acct_out[0] = '\0';
  print_delayacct (&ts);

  HEGEL_ASSERT (has ("COMPACT") == (v >= 11), "version %d: COMPACT shown %d", v, has ("COMPACT"));
  HEGEL_ASSERT (has ("WPCOPY") == (v >= 13), "version %d: WPCOPY shown %d", v, has ("WPCOPY"));
  HEGEL_ASSERT (has ("IRQ") == (v >= 14), "version %d: IRQ shown %d", v, has ("IRQ"));
  HEGEL_ASSERT (has ("delay max") == (v >= 16), "version %d: max column %d", v,
                has ("delay max"));
  HEGEL_ASSERT (has ("delay max timestamp") == (v >= 17), "version %d: timestamp column %d", v,
                has ("delay max timestamp"));
  snprintf (want, sizeof want, "%15llu", (unsigned long long) ts.cpu_count);
  HEGEL_ASSERT (has (want), "cpu_count %s missing", want);
  snprintf (want, sizeof want, "%15llu", (unsigned long long) ts.cpu_delay_total);
  HEGEL_ASSERT (has (want), "cpu_delay_total %s missing", want);
}

static void test_format_timespec (hegel_testcase *tc)
{
  struct __kernel_timespec t;
  const char *s;
  int wide = hegel_draw_int (tc, 0, 1);
  t.tv_sec = wide ? hegel_draw_i64 (tc, INT64_MIN, INT64_MAX)
                  : hegel_draw_i64 (tc, -100000000000LL, 100000000000LL);
  t.tv_nsec = hegel_draw_int (tc, 0, 1) ? 0 : hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
  if (hegel_draw_int (tc, 0, 9) == 0)
    t.tv_sec = 0;
  s = format_timespec (&t);
  if (t.tv_sec == 0 && t.tv_nsec == 0) {
    HEGEL_ASSERT (strcmp (s, "N/A") == 0, "zero timespec gave '%s'", s);
    return;
  }
  if (strcmp (s, "N/A") == 0)
    return;
  HEGEL_ASSERT (memchr (s, '\0', 32) != NULL, "result not terminated inside its 32-byte buffer");
  {
    struct tm tm;
    time_t sec = (time_t) t.tv_sec;
    char ref[64];
    HEGEL_ASSERT (localtime_r (&sec, &tm) != NULL, "a date for a time localtime_r rejects");
    strftime (ref, sizeof ref, "%Y-%m-%dT%H:%M:%S", &tm);
    HEGEL_ASSERT (strcmp (s, ref) == 0, "tv_sec %lld: '%s', want '%s'", (long long) t.tv_sec, s,
                  ref);
  }
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_print, 1000);
  rc |= hegel_run_test_result_n (test_format_timespec, 1000);
  return rc;
}
