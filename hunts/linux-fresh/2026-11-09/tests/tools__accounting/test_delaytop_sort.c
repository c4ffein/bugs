/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* delaytop: sort_tasks() / compare_tasks() / average_ms().
**
** For any task table (counts and totals drawn small to force ties, or
** full-range) and any sort field:
**   - sort_tasks() permutes the table (same pids, each row intact);
**   - afterwards average_ms(total, count) of the field is non-increasing;
**   - compare_tasks is antisymmetric (sign(cmp(a,b)) == -sign(cmp(b,a)))
**     and cmp(a,a) == 0, as qsort requires;
**   - average_ms(t, 0) == 0 and average_ms(t, c) == t / 1e6 / c. */
#include "acct_fake.h"
#include "delaytop.c"
#undef main
#undef exit
#undef printf

static unsigned long long fld (const struct task_info *t, unsigned long off)
{
  return *(const unsigned long long *) ((const char *) t + off);
}

static double avg_of (const struct task_info *t, const struct field_desc *f)
{
  unsigned long long c = fld (t, f->count_offset);
  return c ? (double) fld (t, f->total_offset) / 1000000.0 / c : 0;
}

static int sgn (int x) { return (x > 0) - (x < 0); }

static void test_sort (hegel_testcase *tc)
{
  static struct task_info before[64];
  int n = hegel_draw_int (tc, 0, 40), i, j, nf = 0;
  int small = hegel_draw_int (tc, 0, 1);
  const struct field_desc *f;

  for (f = sort_fields; f->name; f++)
    nf++;
  cfg.sort_field = &sort_fields[hegel_draw_int (tc, 0, nf - 1)];
  memset (tasks, 0, sizeof (struct task_info) * 64);
  for (i = 0; i < n; i++) {
    struct task_info *t = &tasks[i];
    unsigned long long *p;
    t->pid = i + 1;
    t->tgid = i + 1;
    snprintf (t->command, sizeof t->command, "t%d", i);
    for (p = &t->cpu_count; p <= &t->mem_delay_total; p++)
      *p = small ? (unsigned long long) hegel_draw_int (tc, 0, 3) * 1000000ULL
                 : hegel_draw_u64 (tc, 0, UINT64_MAX);
  }
  task_count = n;
  memcpy (before, tasks, sizeof (struct task_info) * (size_t) n);

  for (i = 0; i < n; i++) {
    HEGEL_ASSERT (compare_tasks (&tasks[i], &tasks[i]) == 0, "cmp(a, a) != 0");
    for (j = 0; j < n; j++)
      HEGEL_ASSERT (sgn (compare_tasks (&tasks[i], &tasks[j]))
                    == -sgn (compare_tasks (&tasks[j], &tasks[i])),
                    "compare_tasks not antisymmetric on rows %d, %d", i, j);
  }

  sort_tasks ();

  for (i = 0; i < n; i++) {
    int pid = tasks[i].pid;
    HEGEL_ASSERT (pid >= 1 && pid <= n, "row %d has pid %d", i, pid);
    HEGEL_ASSERT (memcmp (&tasks[i], &before[pid - 1], sizeof (struct task_info)) == 0,
                  "row for pid %d changed while sorting", pid);
    for (j = 0; j < i; j++)
      HEGEL_ASSERT (tasks[j].pid != pid, "pid %d twice", pid);
    if (i > 0)
      HEGEL_ASSERT (avg_of (&tasks[i - 1], cfg.sort_field) >= avg_of (&tasks[i], cfg.sort_field),
                    "%s averages out of order at %d: %g then %g", cfg.sort_field->name, i,
                    avg_of (&tasks[i - 1], cfg.sort_field), avg_of (&tasks[i], cfg.sort_field));
  }
  {
    unsigned long long t = hegel_draw_u64 (tc, 0, UINT64_MAX);
    unsigned long long c = hegel_draw_u64 (tc, 1, UINT64_MAX);
    HEGEL_ASSERT (average_ms (t, 0) == 0, "average_ms(t, 0) = %g", average_ms (t, 0));
    HEGEL_ASSERT (average_ms (t, c) == (double) t / 1000000.0 / c, "average_ms");
  }
}

int main (void)
{
  hegel_run_test_n (test_sort, 1000);
  return 0;
}
