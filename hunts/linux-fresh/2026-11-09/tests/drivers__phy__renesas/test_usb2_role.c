/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-usb2.c: the "role" sysfs attribute (role_store/role_show).
**
** Properties, on a drawn configuration, over a drawn sequence of writes
** (valid words with or without the trailing newline, other strings), with
** the ID / VBUS pins changing between writes:
**   - before any OTG-capable PHY is initialized, or on a non-OTG channel,
**     both return -EIO;
**   - a string that is neither "host" nor "peripheral" (sysfs_streq) gives
**     -EINVAL and changes nothing;
**   - asking for the current mode gives -EINVAL and changes nothing;
**   - asking for the other mode returns count, and role_show then reports
**     exactly that mode (round trip), whatever A/B-device the pins say;
**   - the channel lock is released after every call.
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-usb2.c"
#include "usb2_setup.h"

static void test_role (hegel_testcase * tc)
{
  usb2_draw_env (tc, HEGEL_DRAW_BOOL ());
  int ret = usb2_probe (tc);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct rcar_gen3_chan * ch = env.ch;
  char buf[64];

  bool do_init = hegel_draw_int (tc, 0, 4) != 0;
  if (do_init) {
    int idx = hegel_draw_int (tc, PHY_INDEX_BOTH_HC, PHY_INDEX_EHCI);
    ret = ch->rphys[idx].phy->ops->init (ch->rphys[idx].phy);
    HEGEL_ASSERT (ret == 0, "init returned %d", ret);
  }
  bool usable = ch->is_otg_channel && do_init;

  int n = hegel_draw_int (tc, 1, 8);
  for (int k = 0; k < n; k++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    /* the cable may change between writes (no interrupt delivered) */
    if (HEGEL_DRAW_BOOL ()) {
      u32 adp = sim_reg32 (USB2_ADPCTRL) & ~(USB2_ADPCTRL_IDDIG | USB2_ADPCTRL_VBUSVALID);
      sim_set32 (USB2_ADPCTRL, adp | ((u32) hegel_draw_int (tc, 0, 3) << 18));
      u32 line = sim_reg32 (USB2_LINECTRL1) & ~USB2_LINECTRL1_USB2_IDMON;
      sim_set32 (USB2_LINECTRL1, line | (u32) hegel_draw_int (tc, 0, 1));
    }
    char req[32];
    int kind = hegel_draw_int (tc, 0, 5);
    int want_mode = -1;                        /* 1 host, 0 peripheral, -1 invalid */
    switch (kind) {
    case 0: strcpy (req, "host"); want_mode = 1; break;
    case 1: strcpy (req, "host\n"); want_mode = 1; break;
    case 2: strcpy (req, "peripheral"); want_mode = 0; break;
    case 3: strcpy (req, "peripheral\n"); want_mode = 0; break;
    default: hegel_draw_regex (tc, "[a-z\\n ]{0,12}", req, sizeof req);
             if (sysfs_streq (req, "host")) want_mode = 1;
             else if (sysfs_streq (req, "peripheral")) want_mode = 0;
    }
    hegel_stop_span (tc, 0);

    bool host_before = usb2_hw_is_host ();
    u32 commctrl_before = sim_reg32 (USB2_COMMCTRL);
    char note[96];
    snprintf (note, sizeof note, "write %d: '%s' (host_before=%d)", k, req, host_before);
    hegel_note (tc, note);
    ssize_t s = role_store (&env.pdev.dev, NULL, req, strlen (req));
    HEGEL_ASSERT (ch->lock.held == 0, "lock held after role_store");

    if (!usable) {
      HEGEL_ASSERT (s == -EIO, "role_store on unusable channel returned %zd", s);
      HEGEL_ASSERT (role_show (&env.pdev.dev, NULL, buf) == -EIO, "role_show not -EIO");
      continue;
    }
    if (want_mode < 0 || want_mode == (int) host_before) {
      HEGEL_ASSERT (s == -EINVAL, "role_store('%s') returned %zd, want -EINVAL", req, s);
      HEGEL_ASSERT (sim_reg32 (USB2_COMMCTRL) == commctrl_before,
                    "rejected role_store changed COMMCTRL");
    } else {
      HEGEL_ASSERT (s == (ssize_t) strlen (req), "role_store('%s') returned %zd", req, s);
      HEGEL_ASSERT (usb2_hw_is_host () == (bool) want_mode,
                    "after role_store('%s') host=%d", req, usb2_hw_is_host ());
      memset (buf, 0, sizeof buf);
      ssize_t r = role_show (&env.pdev.dev, NULL, buf);
      HEGEL_ASSERT (r > 0 && !strcmp (buf, want_mode ? "host\n" : "peripheral\n"),
                    "role_show after storing '%s' gives '%s' (%zd)", req, buf, r);
    }
  }
}

int main (void)
{
  usb2_force_irq = 1;
  hegel_run_test_n (test_role, 1000);
  return 0;
}
