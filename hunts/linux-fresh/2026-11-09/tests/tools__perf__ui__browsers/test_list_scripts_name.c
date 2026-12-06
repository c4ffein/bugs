/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Suspect: list_scripts() (scripts.c), custom-perf branch.
**
**   char script_name[SCRIPT_FULLPATH_LEN];   // 256
**   const char *perf = perf_exe(pbuf, sizeof pbuf);   // pbuf[256], up to 255
**   char script_args[50];                    // input window caps at 49 chars
**   ...
**   sprintf(script_name, "%s script %s", perf, script_args);
**
** script_name is 256 bytes but the formatted string is
** strlen(perf) + 8 (" script ") + strlen(script_args) + 1.  With a long
** install path (perf is found via /proc/self/exe, so realistically it can
** approach 255 bytes) and a non-empty custom argument, that exceeds 256 and
** sprintf overflows script_name on the stack.
**
** Property: the formatted command fits SCRIPT_FULLPATH_LEN.  The buffer is
** over-allocated to 1024 with a guard byte at offset 256; the test fails if
** the write reaches it (ASan would also report the stack overflow in the real
** code).  We assume the input-window bound (args <= 49) and realistic path
** lengths; a red here is the overflow. */
#include "perf_repro.h"
#include "hegel_c.h"

static void draw_path (hegel_testcase *tc, char *buf, int cap, int want_len)
{
  int n = want_len < cap ? want_len : cap - 1;
  for (int i = 0; i < n; i++)
    buf[i] = (char) hegel_draw_int (tc, 'a', 'z');
  buf[n] = 0;
}

static void test_name (hegel_testcase *tc)
{
  /* perf_exe writes at most sizeof(pbuf)-1 == 255 bytes */
  int perf_len = hegel_draw_int (tc, 1, 255);
  /* the input window (tui/util.c) caps args at sizeof(buf)-1 == 49 */
  int args_len = hegel_draw_int (tc, 0, 49);

  char perf[256], args[50];
  draw_path (tc, perf, sizeof perf, perf_len);
  draw_path (tc, args, sizeof args, args_len);

  char *big = hegel_alloc (tc, 1024);
  big[SCRIPT_FULLPATH_LEN] = '\x7f';   /* guard just past the real buffer */

  size_t need = strlen (perf) + strlen (" script ") + strlen (args) + 1;
  char note[96];
  snprintf (note, sizeof note, "perf_len=%zu args_len=%zu need=%zu cap=%d", strlen (perf),
            strlen (args), need, SCRIPT_FULLPATH_LEN);
  hegel_note (tc, note);

  list_scripts_custom_sprintf (big, perf, args);

  HEGEL_ASSERT (big[SCRIPT_FULLPATH_LEN] == '\x7f',
                "sprintf wrote past script_name[%d]: perf=%zu + \" script \" + args=%zu + NUL = %zu",
                SCRIPT_FULLPATH_LEN, strlen (perf), strlen (args), need);
}

int main (void)
{
  hegel_run_test_n (test_name, 1000);
  return 0;
}
