/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* delaytop: read_psi_stats() against a model of /proc/pressure/{cpu,
** memory,io,irq}.
**
** For any set of present / missing files, each with up to four lines that
** are well-formed "some|full avg10=X avg60=Y avg300=Z total=N", malformed
** (a field missing, a misspelt key, a non-number), or unrelated text:
**   - with /proc/pressure absent it returns -1;
**   - otherwise it returns the number of warnings: missing files plus the
**     lines starting with "some" / "full" (only "full" in irq) that do not
**     parse;
**   - for every (file, kind) whose lines all parse, the stored averages
**     and total are the last such line's values;
**   - a kind with no line at all reads 0. */
#include "acct_fake.h"
#include "delaytop.c"
#undef main
#undef exit
#undef printf

enum { F_CPU, F_MEM, F_IO, F_IRQ, NF };
static const char *const paths[NF] = { PSI_CPU_PATH, PSI_MEMORY_PATH, PSI_IO_PATH, PSI_IRQ_PATH };

struct kind_model { int lines, bad; double a10, a60, a300; unsigned long long total; };

static double *psi_field (int f, int full, int which)
{
  switch (f) {
  case F_CPU:
    return full ? (double *[]) { &psi.cpu_full_avg10, &psi.cpu_full_avg60,
                                 &psi.cpu_full_avg300 }[which]
                : (double *[]) { &psi.cpu_some_avg10, &psi.cpu_some_avg60,
                                 &psi.cpu_some_avg300 }[which];
  case F_MEM:
    return full ? (double *[]) { &psi.memory_full_avg10, &psi.memory_full_avg60,
                                 &psi.memory_full_avg300 }[which]
                : (double *[]) { &psi.memory_some_avg10, &psi.memory_some_avg60,
                                 &psi.memory_some_avg300 }[which];
  case F_IO:
    return full ? (double *[]) { &psi.io_full_avg10, &psi.io_full_avg60,
                                 &psi.io_full_avg300 }[which]
                : (double *[]) { &psi.io_some_avg10, &psi.io_some_avg60,
                                 &psi.io_some_avg300 }[which];
  default:
    return (double *[]) { &psi.irq_full_avg10, &psi.irq_full_avg60,
                          &psi.irq_full_avg300 }[which];
  }
}

static unsigned long long *psi_total (int f, int full)
{
  switch (f) {
  case F_CPU: return full ? &psi.cpu_full_total : &psi.cpu_some_total;
  case F_MEM: return full ? &psi.memory_full_total : &psi.memory_some_total;
  case F_IO:  return full ? &psi.io_full_total : &psi.io_some_total;
  default:    return &psi.irq_full_total;
  }
}

static void test_psi (hegel_testcase *tc)
{
  struct kind_model km[NF][2];
  int present = hegel_draw_int (tc, 0, 9) != 0;
  int expect_err = 0, f, k, ret;

  memset (km, 0, sizeof km);
  acct_reset ();
  acct_nfiles = 0;
  acct_psi_present = present;
  memset (&psi, 0x5A, sizeof psi);

  for (f = 0; f < NF; f++) {
    char *data;
    size_t used = 0, cap = 1024;
    int nlines, l;
    if (hegel_draw_int (tc, 0, 7) == 0) {       /* file missing */
      expect_err++;
      continue;
    }
    data = hegel_alloc (tc, cap);
    nlines = hegel_draw_int (tc, 0, 4);
    for (l = 0; l < nlines; l++) {
      int full = hegel_draw_int (tc, 0, 1);
      int shape = hegel_draw_int (tc, 0, 5);  /* 0..2 good, 3 missing field, 4 bad key, 5 text */
      int a = hegel_draw_int (tc, 0, 10000), b = hegel_draw_int (tc, 0, 10000);
      int c = hegel_draw_int (tc, 0, 10000);
      unsigned long long tot = hegel_draw_u64 (tc, 0, UINT64_MAX);
      const char *kw = full ? "full" : "some";
      char line[200];
      int counts = !(f == F_IRQ && !full);    /* irq parses "full" lines only */
      switch (shape) {
      case 3:
        snprintf (line, sizeof line, "%s avg10=%d.%02d avg60=%d.%02d total=%llu\n", kw,
                  a / 100, a % 100, b / 100, b % 100, tot);
        break;
      case 4:
        snprintf (line, sizeof line, "%s avg10=%d.%02d avg6O=%d.%02d avg300=%d.%02d total=%llu\n",
                  kw, a / 100, a % 100, b / 100, b % 100, c / 100, c % 100, tot);
        break;
      case 5:
        snprintf (line, sizeof line, "%s\n", full ? "pressure" : "n/a");
        counts = 0;
        break;
      default:
        snprintf (line, sizeof line, "%s avg10=%d.%02d avg60=%d.%02d avg300=%d.%02d total=%llu\n",
                  kw, a / 100, a % 100, b / 100, b % 100, c / 100, c % 100, tot);
        break;
      }
      if (used + strlen (line) >= cap)
        break;
      memcpy (data + used, line, strlen (line));
      used += strlen (line);
      if (!counts)
        continue;
      km[f][full].lines++;
      if (shape >= 3) {
        km[f][full].bad++;
        expect_err++;
      } else {
        km[f][full].a10 = a / 100 + (a % 100) / 100.0;
        km[f][full].a60 = b / 100 + (b % 100) / 100.0;
        km[f][full].a300 = c / 100 + (c % 100) / 100.0;
        km[f][full].total = tot;
        {
          /* what %lf really yields for the text written */
          char tmp[32];
          snprintf (tmp, sizeof tmp, "%d.%02d", a / 100, a % 100);
          km[f][full].a10 = strtod (tmp, NULL);
          snprintf (tmp, sizeof tmp, "%d.%02d", b / 100, b % 100);
          km[f][full].a60 = strtod (tmp, NULL);
          snprintf (tmp, sizeof tmp, "%d.%02d", c / 100, c % 100);
          km[f][full].a300 = strtod (tmp, NULL);
        }
      }
    }
    acct_add_file (paths[f], data, used);
  }

  ret = read_psi_stats ();
  if (!present) {
    HEGEL_ASSERT (ret == -1, "no /proc/pressure, yet returned %d", ret);
    return;
  }
  HEGEL_ASSERT (ret == expect_err, "returned %d warnings, the model counts %d", ret, expect_err);
  for (f = 0; f < NF; f++)
    for (k = 0; k < 2; k++) {
      struct kind_model *mm = &km[f][k];
      if (f == F_IRQ && k == 0)
        continue;
      if (mm->lines == 0) {
        HEGEL_ASSERT (*psi_field (f, k, 0) == 0 && *psi_total (f, k) == 0,
                      "%s %s: no line, yet avg10 %g total %llu", paths[f], k ? "full" : "some",
                      *psi_field (f, k, 0), *psi_total (f, k));
      } else if (mm->bad == 0) {
        HEGEL_ASSERT (*psi_field (f, k, 0) == mm->a10 && *psi_field (f, k, 1) == mm->a60
                      && *psi_field (f, k, 2) == mm->a300 && *psi_total (f, k) == mm->total,
                      "%s %s: stored %g/%g/%g/%llu, last line says %g/%g/%g/%llu", paths[f],
                      k ? "full" : "some", *psi_field (f, k, 0), *psi_field (f, k, 1),
                      *psi_field (f, k, 2), *psi_total (f, k), mm->a10, mm->a60, mm->a300,
                      mm->total);
      }
    }
}

int main (void)
{
  hegel_run_test_n (test_psi, 1000);
  return 0;
}
