/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* video_is_primary_device (arch/sparc/video/video-common.c).
**
** Contract (from the code and its callers: fbcon_select_primary, drm_sysfs
** boot_display, nouveau's bIsPrimary): a device is the primary display iff
** the user did not pick the console on the command line, and the device has
** an OF node that is the firmware's console node (of_console_device).
** Properties:
**   - result == (!console_set_on_cmdline && node && node == of_console_device);
**   - in particular a device without an OF node is never primary, even when
**     of_console_device is also NULL (NULL == NULL must not count);
**   - at most one of several devices is primary at a time (they have distinct
**     nodes), and exactly one when the console node belongs to one of them
**     and the cmdline flag is clear;
**   - the call is pure: no global or device field changes, same answer twice. */
#include "hegel_c.h"
#include <string.h>
#include "arch/sparc/video/video-common.c"

int console_set_on_cmdline;
struct device_node *of_console_device;

#define MAX_DEV 6

static void test_primary (hegel_testcase *tc)
{
  struct device_node nodes[MAX_DEV + 1];
  struct device devs[MAX_DEV];
  int n, i, cons, primaries = 0, owner = -1, cmdline;
  char note[96];

  memset (nodes, 0, sizeof nodes);
  memset (devs, 0, sizeof devs);
  n = hegel_draw_int (tc, 1, MAX_DEV);
  for (i = 0; i < n; i++) {
    /* Each device has its own node, or none. */
    devs[i].of_node = hegel_draw_bool (tc) ? &nodes[i] : NULL;
    devs[i].driver_data = &devs[i];
  }
  /* Console node: none, one of the device nodes, or a node no device has. */
  cons = hegel_draw_int (tc, -1, MAX_DEV);
  of_console_device = cons < 0 ? NULL : &nodes[cons < n ? cons : MAX_DEV];
  cmdline = hegel_draw_int (tc, 0, 2);   /* 0, 1, or another non-zero value */
  console_set_on_cmdline = cmdline == 2 ? -7 : cmdline;
  snprintf (note, sizeof note, "%d devices, console node %d, cmdline %d", n, cons,
            console_set_on_cmdline);
  hegel_note (tc, note);

  for (i = 0; i < n; i++) {
    struct device_node *node = devs[i].of_node;
    struct device_node *cons_before = of_console_device;
    int cmd_before = console_set_on_cmdline;
    bool want = !console_set_on_cmdline && node && node == of_console_device;
    bool got = video_is_primary_device (&devs[i]);
    HEGEL_ASSERT (got == want, "device %d (node %s): got %d, expected %d", i,
                  node ? "set" : "NULL", got, want);
    HEGEL_ASSERT (video_is_primary_device (&devs[i]) == got, "device %d: answer changed", i);
    HEGEL_ASSERT (devs[i].of_node == node && devs[i].driver_data == &devs[i]
                  && of_console_device == cons_before && console_set_on_cmdline == cmd_before,
                  "device %d: call changed state", i);
    if (got) {
      primaries++;
      owner = i;
    }
  }
  HEGEL_ASSERT (primaries <= 1, "%d primary devices", primaries);
  if (!console_set_on_cmdline && cons >= 0 && cons < n && devs[cons].of_node)
    HEGEL_ASSERT (primaries == 1 && owner == cons, "console owner %d not the primary (%d)", cons,
                  owner);
}

int main (void)
{
  return hegel_run_test_result_n (test_primary, 500);
}
