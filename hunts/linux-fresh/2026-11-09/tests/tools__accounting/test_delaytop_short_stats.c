/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* delaytop: fetch_and_fill_task_info() on a STATS attribute shorter than
** the struct taskstats delaytop was built with.
**
** struct taskstats grows at its end with each TASKSTATS_VERSION (irq_*
** came with 14, *_max / *_min with 16, *_max_ts with 17), and the kernel
** sends its own sizeof: a delaytop built from v7.4 headers running on an
** older kernel receives a shorter attribute.  fetch_and_fill_task_info
** copies sizeof(struct taskstats) from the attribute regardless of its
** nla_len.
**
** Property: for any payload length L < sizeof(struct taskstats), a
** recorded field whose bytes are not all inside the L the kernel sent is
** 0 (nothing is taken from beyond the attribute); fields inside are
** copied exactly.  The stack is painted 0xEE first so bytes from beyond
** the received message are visible. */
#include "acct_fake.h"
#include "delaytop.c"
#undef main
#undef exit
#undef printf

static void __attribute__ ((noinline)) paint_stack (void)
{
  volatile unsigned char junk[16384];
  size_t i;
  for (i = 0; i < sizeof junk; i++)
    junk[i] = 0xEE;
}

static void test_short_stats (hegel_testcase *tc)
{
  struct taskstats ts;
  struct acct_nl m;
  int pid = hegel_draw_int (tc, 1, 1 << 22);
  size_t len = (size_t) hegel_draw_int (tc, 8, (int) sizeof ts - 1);
  struct task_info *t;
  char note[96];

  acct_draw_taskstats (tc, &ts);
  ts.version = (uint16_t) hegel_draw_int (tc, 1, TASKSTATS_VERSION - 1);
  acct_reset ();
  acct_build_taskstats (&m, 0x20, TASKSTATS_TYPE_AGGR_PID, TASKSTATS_TYPE_PID, (uint32_t) pid,
                        &ts, len);
  acct_queue_reply (m.buf, m.len);
  snprintf (note, sizeof note, "STATS payload %zu of %zu bytes, version %u", len, sizeof ts,
            ts.version);
  hegel_note (tc, note);

  nl_sd = ACCT_FD;
  family_id = 0x20;
  task_count = 0;
  paint_stack ();
  fetch_and_fill_task_info (pid, "short");

  HEGEL_ASSERT (task_count == 1, "task_count %d", task_count);
  t = &tasks[0];
#define CHECK(f) \
  do { \
    if (offsetof (struct taskstats, f) + sizeof ts.f <= len) \
      HEGEL_ASSERT (t->f == ts.f, #f " (inside the attribute) %llu, sent %llu", \
                    (unsigned long long) t->f, (unsigned long long) ts.f); \
    else \
      HEGEL_ASSERT (t->f == 0, #f " lies beyond the %zu-byte attribute, yet reads %#llx", len, \
                    (unsigned long long) t->f); \
  } while (0)
  CHECK (cpu_count); CHECK (cpu_delay_total); CHECK (blkio_count); CHECK (blkio_delay_total);
  CHECK (swapin_count); CHECK (swapin_delay_total); CHECK (freepages_count);
  CHECK (freepages_delay_total); CHECK (thrashing_count); CHECK (thrashing_delay_total);
  CHECK (compact_count); CHECK (compact_delay_total); CHECK (wpcopy_count);
  CHECK (wpcopy_delay_total); CHECK (irq_count); CHECK (irq_delay_total);
#undef CHECK
}

int main (void)
{
  hegel_run_test_n (test_short_stats, 500);
  return 0;
}
