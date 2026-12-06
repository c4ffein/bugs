/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  __exfat_fs_error()
** Property:  the three errors= modes do what the comment above the function
**            says and nothing else.  errors=continue: the super block's
**            flags are untouched and nothing panics.  errors=panic: panic is
**            called once.  errors=remount-ro: SB_RDONLY is set, every other
**            flag bit is kept, and "set read-only" is logged once, unless
**            the file system already is read-only, in which case nothing
**            changes and nothing is logged.  The error itself is logged
**            once when `report` is set and not at all when it is 0 (the
**            rate-limited callers pass __ratelimit()'s verdict)
** Contract:  misc.c:18-25 (the comment); fs/exfat/exfat_fs.h:741-745 (the
**            two wrappers and what `report` is); callers
**            fs/exfat/fatent.c:116-137, fs/exfat/cache.c:273; the mode
**            comes from the errors= mount option (enum exfat_error_mode)
** Inputs:    errors mode: each of the three; s_flags: any 64 bits, half of
**            the draws with SB_RDONLY forced on or off; report 0 or 1
** Would catch: "|=" turned into "=" (every other mount flag lost on the
**            first error); a remount-ro under errors=continue; the
**            read-only message logged again on every error of an already
**            read-only mount; a rate-limited error still printed
** Artifact risk: printk and panic are the shim's counters (shim/kshim.h);
**            panic() returns here, so the code after it runs, which in
**            this function is nothing (an if / else-if chain) */

#include "common.h"

static void prop_fs_error_modes (hegel_testcase * tc)
{
  struct exfat_sb_info sbi;
  struct super_block   sb;
  char buf[128];

  memset (&sbi, 0, sizeof (sbi));
  memset (&sb, 0, sizeof (sb));
  sb.s_fs_info = &sbi;
  strcpy (sb.s_id, "hegel0");

  int mode = hegel_draw_int (tc, 0, 2);
  sbi.options.errors = mode == 0 ? EXFAT_ERRORS_CONT
                     : mode == 1 ? EXFAT_ERRORS_PANIC : EXFAT_ERRORS_RO;

  unsigned long flags = (unsigned long) hegel_draw_u64 (tc, 0, UINT64_MAX);
  int force = hegel_draw_int (tc, 0, 2);
  if (force == 1)
    flags |= SB_RDONLY;
  else if (force == 2)
    flags &= ~SB_RDONLY;
  sb.s_flags = flags;

  int  report     = hegel_draw_bool (tc) ? 1 : 0;
  bool was_rdonly = (flags & SB_RDONLY) != 0;

  snprintf (buf, sizeof (buf), "errors=%s s_flags=0x%lx report=%d",
            mode == 0 ? "continue" : mode == 1 ? "panic" : "remount-ro", flags, report);
  hegel_note (tc, buf);

  kshim_printk_calls = 0;
  kshim_panic_calls  = 0;

  __exfat_fs_error (&sb, report, "test error %d at cluster %u", 7, 42u);

  bool goes_ro = sbi.options.errors == EXFAT_ERRORS_RO && !was_rdonly;

  HEGEL_ASSERT_EQ (kshim_panic_calls, sbi.options.errors == EXFAT_ERRORS_PANIC ? 1 : 0,
                   "panic calls");
  HEGEL_ASSERT_EQ (sb.s_flags, goes_ro ? (flags | SB_RDONLY) : flags,
                   "s_flags after the error (before: 0x%lx)", flags);
  HEGEL_ASSERT_EQ (kshim_printk_calls, report + (goes_ro ? 1 : 0), "messages logged");
  HEGEL_ASSERT_STR_EQ (sb.s_id, "hegel0");
}

int main (void)
{
  hegel_run_test_n (prop_fs_error_modes, 1000);
  return 0;
}
