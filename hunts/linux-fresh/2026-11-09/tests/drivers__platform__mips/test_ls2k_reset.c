/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* ls2k-reset.c on a fake PM MMIO window (DT: 0x422 bytes at 0x1fe07000;
** the test maps just past RST_CNT so ASan sees any access beyond it).
** Properties:
**   1. no "loongson,ls2k-pm" node -> -ENODEV, hooks untouched;
**      iomap failure -> -ENOMEM, hooks untouched; the node reference taken
**      is always dropped (gets == puts);
**   2. success installs both hooks;
**   3. restart writes 1 to RST_CNT and nothing else;
**   4. poweroff writes the PM1_STS value it read back (write-1-to-clear),
**      then PM1_CNT = SLP_EN (bit 13) | SLP_TYP = 7 (S5, bits 12:10), and
**      touches nothing else. */
#include "hegel_c.h"
#include "ls2k-reset.c"

#define WIN (RST_CNT + 4)

static void dummy_restart (char *c) { (void)c; }
static void dummy_poweroff (void) { }

static void test_ls2k (hegel_testcase *tc)
{
  int which = hegel_draw_int (tc, 0, 2);   /* 0 no node, 1 iomap fails, 2 ok */
  kshim_have_pm_node = which != 0;
  kshim_iomap_fails = which == 1;
  u8 *win = malloc (WIN);
  u8 init[WIN];
  hegel_draw_bytes (tc, WIN, WIN, init, WIN);
  memcpy (win, init, WIN);
  kshim_mmio = win;
  kshim_mmio_len = WIN;
  _machine_restart = dummy_restart;
  pm_power_off = dummy_poweroff;
  char buf[64];
  snprintf (buf, sizeof buf, "case=%d", which);
  hegel_note (tc, buf);

  int rc = ls2k_reset_init ();
  HEGEL_ASSERT (kshim_node_gets == kshim_node_puts, "node refs: %d gets, %d puts",
                kshim_node_gets, kshim_node_puts);
  if (which == 0 || which == 1) {
    HEGEL_ASSERT (rc == (which == 0 ? -ENODEV : -ENOMEM), "case %d: init returned %d", which, rc);
    HEGEL_ASSERT (_machine_restart == dummy_restart && pm_power_off == dummy_poweroff,
                  "hooks replaced although init failed");
    free (win);
    return;
  }
  HEGEL_ASSERT (rc == 0, "init returned %d", rc);
  HEGEL_ASSERT (_machine_restart == ls2k_restart && pm_power_off == ls2k_poweroff,
                "hooks not installed");

  if (HEGEL_DRAW_BOOL ()) {
    char cmd[16] = "";
    _machine_restart (cmd);
    for (int i = 0; i < WIN; i++) {
      if (i >= RST_CNT && i < RST_CNT + 4)
        continue;
      HEGEL_ASSERT (win[i] == init[i], "restart touched byte 0x%x", i);
    }
    u32 r;
    memcpy (&r, win + RST_CNT, 4);
    HEGEL_ASSERT (r == 1, "RST_CNT = 0x%x", r);
  } else {
    pm_power_off ();
    u32 sts0, sts, cnt;
    memcpy (&sts0, init + PM1_STS, 4);
    memcpy (&sts, win + PM1_STS, 4);
    memcpy (&cnt, win + PM1_CNT, 4);
    HEGEL_ASSERT (sts == sts0, "PM1_STS written 0x%x, read 0x%x", sts, sts0);
    HEGEL_ASSERT ((cnt >> 13) & 1, "SLP_EN not set: PM1_CNT 0x%x", cnt);
    HEGEL_ASSERT (((cnt >> 10) & 7) == 7, "SLP_TYP %u, expected 7 (S5)", (cnt >> 10) & 7);
    HEGEL_ASSERT ((cnt & ~0x3c00u) == 0, "PM1_CNT has stray bits: 0x%x", cnt);
    for (int i = 0; i < WIN; i++) {
      if ((i >= PM1_STS && i < PM1_STS + 4) || (i >= PM1_CNT && i < PM1_CNT + 4))
        continue;
      HEGEL_ASSERT (win[i] == init[i], "poweroff touched byte 0x%x", i);
    }
  }
  free (win);
}

int main (void)
{
  return hegel_run_test_result_n (test_ls2k, 500);
}
