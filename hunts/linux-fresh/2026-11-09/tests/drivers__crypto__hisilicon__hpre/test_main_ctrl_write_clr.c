/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_ctrl_debug_write on the PF's "rdclr_en" debugfs file (HPRE_CLEAR_ENABLE).
**
** Contract (hpre_clear_enable_write): the file takes 0 or 1, anything else is -EINVAL; on
** success bit 0 of HPRE_CTRL_CNT_CLR_CE becomes the value and the other 31 bits are kept.
** Model: the test formats a known value v (decimal / 0x / 0X / 0-octal, optional '+' and
** '\n'), so it knows what kstrtoul parses; strings of 20+ bytes must get -ENOSPC.
**
** Suspect: the parsed value is an unsigned long, hpre_clear_enable_write takes a u32, so
** v = 2^32 or 2^32 + 1 is truncated to 0 / 1 before the "val != 1 && val != 0" check and
** accepted.  Expected red (shrinks to "4294967296" or its hex form). */
#include "main_harness.h"
#include "main_values.h"

static void
test_ctrl_write_clr (hegel_testcase *tc)
{
  struct hm_fix f;
  struct dentry *d;
  struct file filp;
  char buf[64], note[160];
  uint64_t v;
  u32 pre, post;
  loff_t pos;
  ssize_t r;
  int len;

  hm_init (&f, QM_HW_V2, 0);
  if (hpre_pre_store_cap_reg (f.qm) != 0 || hpre_ctrl_debug_init (f.qm) != 0) {
    hegel_health_fail ("hpre: debugfs setup failed on V2 defaults");
    return;
  }
  d = hm_find_file ("rdclr_en", 0);
  if (!d) {
    hegel_health_fail ("hpre: rdclr_en not created");
    return;
  }

  pre = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  hm_set (&f, HPRE_CTRL_CNT_CLR_CE, pre);

  v = hmv_draw_u64 (tc);
  len = hmv_format (tc, v, buf, sizeof (buf));
  snprintf (note, sizeof (note), "write \"%.*s\" (len %d, v=%llu = 0x%llx), reg before 0x%08x",
            len && buf[len - 1] == '\n' ? len - 1 : len, buf, len, (unsigned long long)v,
            (unsigned long long)v, pre);
  hegel_note (tc, note);

  filp.private_data = d->data;
  pos = 0;
  r = hpre_ctrl_debug_write (&filp, buf, (size_t)len, &pos);
  post = hm_reg (&f, HPRE_CTRL_CNT_CLR_CE);
  snprintf (note, sizeof (note), "returned %zd, reg after 0x%08x", r, post);
  hegel_note (tc, note);

  if (len >= HPRE_DBGFS_VAL_MAX_LEN) {
    HEGEL_ASSERT (r == -ENOSPC, "len %d >= %d but write returned %zd", len,
                  HPRE_DBGFS_VAL_MAX_LEN, r);
    HEGEL_ASSERT (post == pre, "rejected write changed the register");
  } else if (v <= 1) {
    HEGEL_ASSERT (r == len, "valid value %llu rejected: %zd", (unsigned long long)v, r);
    HEGEL_ASSERT (post == ((pre & ~1u) | (u32)v),
                  "reg 0x%08x after writing %llu over 0x%08x (other bits must be kept)",
                  post, (unsigned long long)v, pre);
  } else {
    HEGEL_ASSERT (r < 0, "rdclr_en accepted out-of-contract value %llu (0x%llx): returned %zd",
                  (unsigned long long)v, (unsigned long long)v, r);
    HEGEL_ASSERT (post == pre, "rejected value %llu changed reg 0x%08x -> 0x%08x",
                  (unsigned long long)v, pre, post);
  }

  /* A second write at a nonzero position is ignored (returns 0, no register access). */
  if (r > 0) {
    u32 before = hm_reg (&f, HPRE_CTRL_CNT_CLR_CE);
    loff_t p2 = pos;
    ssize_t r2 = hpre_ctrl_debug_write (&filp, "1", 1, &p2);
    HEGEL_ASSERT (r2 == 0 && hm_reg (&f, HPRE_CTRL_CNT_CLR_CE) == before,
                  "write at pos %lld returned %zd / changed register", (long long)pos, r2);
  }

  hm_fini (&f);
}

int
main (void)
{
  hegel_run_test_n (test_ctrl_write_clr, 1000);
  return 0;
}
