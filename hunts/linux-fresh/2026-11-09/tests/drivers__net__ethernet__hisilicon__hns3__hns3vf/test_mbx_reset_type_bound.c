/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness: an ASSERTING_RESET message from the PF carries a 16-bit
** reset type that hclgevf_mbx_async_handler passes straight to
** set_bit(reset_type, &hdev->reset_pending) — a single unsigned long.
** Property: whatever 16-bit value the PF sends, the handler never sets a
** bit outside reset_pending (shim/hns3_kshim.h's set_bit counts calls on
** the watched word with nr >= BITS_PER_LONG), and it does not crash (ASan:
** a large type lands up to 8 KB further into hclgevf_dev or past it).
** Expected red for any type >= 64: the value is not range-checked against
** HNAE3_MAX_RESET.  Whether a PF can send one is a trust question (the PF
** driver sends its own enum values); this is defensive parsing. */
#include "hns3vf_harness.h"

static void prop (hegel_testcase *tc)
{
  struct hclgevf_dev *hdev = vf_setup (tc, 4, 0);
  u16 rt;
  if (hegel_draw_bool (tc))
    rt = (u16) hegel_draw_int (tc, 0, HNAE3_MAX_RESET + 70);
  else
    rt = (u16) hegel_draw_int (tc, 0, 0xffff);
  char buf[64];
  snprintf (buf, sizeof buf, "reset type from PF = %u", rt);
  hegel_note (tc, buf);

  struct hclge_mbx_pf_to_vf_cmd req;
  memset (&req, 0, sizeof req);
  req.msg.code = cpu_to_le16 (HCLGE_MBX_ASSERTING_RESET);
  memcpy (req.msg.msg_data, &rt, 2);
  vf_deliver (&req, 1);
  HEGEL_ASSERT (atomic_read (&hdev->arq.count) == 1, "reset message not queued");

  shim_setbit_watch = &hdev->reset_pending;
  unsigned long state_before = hdev->state;
  hclgevf_mbx_async_handler (hdev);

  HEGEL_ASSERT (shim_setbit_watch_oob == 0,
                "set_bit(%ld, &reset_pending): bit outside the 64-bit word", shim_setbit_watch_last_nr);
  HEGEL_ASSERT (hdev->state == state_before, "hdev->state changed by a reset message");
  HEGEL_ASSERT (atomic_read (&hdev->arq.count) == 0, "ARQ not drained");
}

int main (void)
{
  hegel_run_test_n (prop, 500);
  return 0;
}
