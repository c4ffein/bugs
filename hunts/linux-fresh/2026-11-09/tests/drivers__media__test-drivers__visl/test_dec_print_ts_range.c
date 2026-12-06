/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_print_ts_idx (visl-dec.c) prints "<name>: <ts>[, vb2_idx: <i>]\n"
** and advances the caller's cursor.  Properties, over the whole u64 range
** of the timestamp (the reference-timestamp controls are __u64 fields that
** userspace fills; nothing bounds them):
**  - the decimal printed is the u64 timestamp;
**  - the cursor advances by exactly the characters written and buflen
**    shrinks by as much, never below 1 (scnprintf keeps room for the NUL),
**    whatever the starting buflen.
** Suspect (from reading): the format is %lld for a u64, so a timestamp
** above INT64_MAX prints negative.  Cosmetic; expected red on that
** assertion only. */
#include "visl_dec_harness.h"

static void test_print_ts (hegel_testcase * tc)
{
  struct vb2_v4l2_buffer * vb = NULL;
  __kernel_size_t buflen, len0;
  u8 * buf, * cur;
  u64 ts;
  int idx = -1;
  size_t wrote;

  vh_reset_shim ();
  buflen = hegel_draw_int (tc, 1, 256);
  ts = HEGEL_DRAW_BOOL () ? hegel_draw_u64 (tc, 0, UINT64_MAX)
                          : hegel_draw_u64 (tc, (u64) INT64_MAX - 2, (u64) INT64_MAX + 2);
  tpg_verbose = HEGEL_DRAW_BOOL ();
  if (HEGEL_DRAW_BOOL ()) {
    idx = hegel_draw_int (tc, 0, VH_MAX_BUFS - 1);
    vb = vh_buffer_new (tc, NULL, idx, 1);
  }
  buf = malloc (buflen);
  memset (buf, 'X', buflen);
  cur = buf;
  len0 = buflen;
  visl_print_ts_idx (&cur, &buflen, "ts", ts, vb ? &vb->vb2_buf : NULL);
  wrote = (size_t) (cur - buf);

  HEGEL_ASSERT (wrote == strnlen ((char *) buf, len0), "cursor moved %zu, wrote %zu",
                wrote, strnlen ((char *) buf, len0));
  HEGEL_ASSERT (buflen == len0 - wrote && buflen >= 1, "buflen %zu after %zu written from %zu",
                (size_t) buflen, wrote, (size_t) len0);
  if (len0 >= 64) {
    char want[80];
    if (tpg_verbose && vb)
      snprintf (want, sizeof want, "ts: %llu, vb2_idx: %d\n", (unsigned long long) ts, idx);
    else
      snprintf (want, sizeof want, "ts: %llu\n", (unsigned long long) ts);
    HEGEL_ASSERT (strcmp ((char *) buf, want) == 0, "printed '%s', want '%s'", buf, want);
  }
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_print_ts, 1000);
  return 0;
}
