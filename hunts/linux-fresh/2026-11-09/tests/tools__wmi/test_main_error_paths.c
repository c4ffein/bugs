/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Property: main() fails cleanly when the device is unusable: it returns a
** non-zero status and does not crash.
**
** Scenarios drawn: node absent, node readable but empty, node returning a
** zero size, node fine but open()/ioctl failing, the first ioctl failing.
**
** main() declares `struct dell_wmi_smbios_buffer *buffer;` without an
** initialiser and its first error path (`goto out` when the size can't be
** read) reaches `free(buffer)` before buffer is assigned.  The Makefile builds
** this file with -ftrivial-auto-var-init=pattern so that read is a fixed
** non-NULL pattern rather than whatever the stack held: ASan then reports
** the free of a pointer that was never malloc()ed.  Also, on the "node
** empty" / "size 0" paths ret is still query_buffer_size()'s EXIT_SUCCESS, so
** main() reports success after printing "Unable to read buffer size". */
#define WMI_SAFE_SPRINTF 1
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

static const char *const scenario_name[] = {
  "node absent", "node empty", "size zero", "open fails", "ioctl fails",
};

static void test_errors (hegel_testcase *tc)
{
  static uint64_t size_word;
  int scenario = hegel_draw_int (tc, 0, 4);
  hegel_note (tc, scenario_name[scenario]);

  fake_reset ();
  size_word = (uint64_t) hegel_draw_int (tc, 52, 4096);
  switch (scenario) {
  case 0:
    break;
  case 1:
    fake_set_file (&fake.dev, (const char *) &size_word, 0);
    break;
  case 2:
    size_word = 0;
    fake_set_file (&fake.dev, (const char *) &size_word, 8);
    break;
  case 3:
    fake_set_file (&fake.dev, (const char *) &size_word, 8);
    fake.dev_open_fails = 1;
    break;
  default:
    fake_set_file (&fake.dev, (const char *) &size_word, 8);
    fake.ioctl_ret = 1;
    break;
  }

  int ret = dell_example_main ();
  HEGEL_ASSERT (ret != 0, "%s: main returned %d (success)", scenario_name[scenario], ret);
  HEGEL_ASSERT (fake.n_ioctl <= 1, "%s: %d ioctls after a failure", scenario_name[scenario],
                fake.n_ioctl);
}

int main (void)
{
  hegel_run_test_n (test_errors, 300);
  return 0;
}
