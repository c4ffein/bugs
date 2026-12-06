/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_get_mb() after flexcan_rx_offload_setup(), on every reachable
** configuration:
**   - mb_count fits the message-buffer RAM: mb_count <= 2 * (512 / mb_size),
**     and <= 64 (the 64-bit IFLAG / IMASK pairs);
**   - every index < mb_count maps to the hardware's own placement (block
**     idx / per, slot idx % per), lies entirely inside regs->mb, never
**     straddles the 512-byte block boundary, and distinct indices never
**     overlap;
**   - an index >= mb_count returns NULL through exactly one WARN_ON. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_harness.h"

static void test_get_mb (hegel_testcase *tc)
{
  struct kh K;
  struct flexcan_priv *priv;
  long off[256];
  unsigned int n, sz, per;
  int err, bad;
  char note[128];

  kh_init (tc, &K);
  priv = K.priv;
  err = flexcan_rx_offload_setup (K.dev);
  HEGEL_ASSERT (err == 0, "flexcan_rx_offload_setup returned %d", err);
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON during rx_offload_setup (%d)", kshim.warns);

  n = priv->mb_count;
  sz = priv->mb_size;
  HEGEL_ASSERT (sz >= sizeof (struct flexcan_mb) + CAN_MAX_DLEN && sz <= 512,
                "mb_size %u out of range", sz);
  per = 512 / sz;
  snprintf (note, sizeof note, "mb_size=%u mb_count=%u per_block=%u", sz, n, per);
  hegel_note (tc, note);

  HEGEL_ASSERT (n >= 1 && n <= 64, "mb_count %u does not fit the 64-bit IFLAG masks", n);
  HEGEL_ASSERT (n <= 2 * per, "mb_count %u > %u mailboxes of %u bytes in 2x512 bytes",
                n, 2 * per, sz);

  for (unsigned int i = 0; i < n; i++) {
    struct flexcan_mb *mb = flexcan_get_mb (priv, (u8) i);

    HEGEL_ASSERT (mb != NULL, "flexcan_get_mb(%u) returned NULL with mb_count=%u", i, n);
    off[i] = kh_mb_off (&K, mb);
    HEGEL_ASSERT (off[i] >= 0 && off[i] + (long) sz <= 1024,
                  "mailbox %u at mb+%ld..%ld leaves regs->mb (1024 bytes)", i, off[i],
                  off[i] + (long) sz);
    HEGEL_ASSERT (off[i] / 512 == (off[i] + (long) sz - 1) / 512,
                  "mailbox %u at mb+%ld (size %u) straddles the 512-byte block boundary",
                  i, off[i], sz);
    HEGEL_ASSERT (off[i] == kh_model_mb_off (sz, i),
                  "mailbox %u at mb+%ld, hardware places it at mb+%ld", i, off[i],
                  kh_model_mb_off (sz, i));
  }
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON for an index < mb_count (%d)", kshim.warns);

  for (unsigned int i = 0; i < n; i++)
    for (unsigned int j = i + 1; j < n; j++)
      HEGEL_ASSERT (off[i] + (long) sz <= off[j] || off[j] + (long) sz <= off[i],
                    "mailboxes %u (mb+%ld) and %u (mb+%ld) overlap (size %u)", i, off[i], j,
                    off[j], sz);

  /* out of range: NULL through the WARN_ON */
  bad = hegel_draw_int (tc, (int) n, 255);
  {
    struct flexcan_mb *mb = flexcan_get_mb (priv, (u8) bad);

    HEGEL_ASSERT (mb == NULL, "flexcan_get_mb(%d) with mb_count=%u returned non-NULL", bad, n);
    HEGEL_ASSERT (kshim.warns == 1, "expected exactly one WARN_ON, got %d", kshim.warns);
  }
}

int main (void)
{
  hegel_run_test_n (test_get_mb, 500);
  return 0;
}
