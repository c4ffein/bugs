/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* toshiba_rbtx4927_restart (arch/mips/txx9/rbtx4927/setup.c).
**
** Property (contract / ordering): from any initial register contents, and
** with the reset-lock register taking a drawn number k of polls before its
** bit 0 reads back set, the restart path
**   - writes 1 to SOFTRESETLOCK first,
**   - polls SOFTRESETLOCK until bit 0 is set (k + 1 reads, no more),
**   - only then writes 1 to SOFTRESET (once),
**   - and falls back to _machine_halt after the reset write, once. */
#include "hegel_c.h"
#include <stdlib.h>
#include <string.h>
#include "arch/mips/txx9/rbtx4927/setup.c"
#include "rbtx_setup_stubs.h"

static void test_setup_restart (hegel_testcase * tc)
{
  char buf[128];
  fake_mmio_reset ();
  st_reset ();
  _machine_halt = st_halt_fn;

  int lock0 = hegel_draw_int (tc, 0, 255);
  int reset0 = hegel_draw_int (tc, 0, 255);
  int k = hegel_draw_int (tc, 0, 50);
  fake_mmio_set (RBTX4927_SOFTRESETLOCK_ADDR, (uint64_t) lock0);
  fake_mmio_set (RBTX4927_SOFTRESET_ADDR, (uint64_t) reset0);
  fake_mmio_set_read_delay (RBTX4927_SOFTRESETLOCK_ADDR, (unsigned) k);
  snprintf (buf, sizeof buf, "lock0 0x%02x reset0 0x%02x, lock bit after %d polls", lock0,
            reset0, k);
  hegel_note (tc, buf);

  toshiba_rbtx4927_restart (NULL);

  struct fake_mmio_reg * lock = fake_mmio_find (RBTX4927_SOFTRESETLOCK_ADDR);
  struct fake_mmio_reg * rst = fake_mmio_find (RBTX4927_SOFTRESET_ADDR);
  HEGEL_ASSERT (lock->nwrites == 1 && lock->val == 1, "lock written %u times, value %llu",
                lock->nwrites, (unsigned long long) lock->val);
  HEGEL_ASSERT (lock->nreads == (unsigned) k + 1, "lock polled %u times, expected %d",
                lock->nreads, k + 1);
  HEGEL_ASSERT (rst->nwrites == 1 && rst->val == 1, "reset written %u times, value %llu",
                rst->nwrites, (unsigned long long) rst->val);
  HEGEL_ASSERT (lock->first_write_seq < rst->first_write_seq, "reset written before the unlock");
  HEGEL_ASSERT (st_halt == 1, "halt called %d times", st_halt);
  HEGEL_ASSERT (st_halt_seq >= rst->last_write_seq, "halt ran before the reset write");
}

int main (void)
{
  hegel_run_test_n (test_setup_restart, 500);
  return 0;
}
