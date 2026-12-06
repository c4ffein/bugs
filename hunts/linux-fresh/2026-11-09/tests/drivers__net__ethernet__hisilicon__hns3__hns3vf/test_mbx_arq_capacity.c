/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Boundary: the ARQ holds HCLGE_MBX_MAX_ARQ_MSG_NUM (1024) messages
** (hclgevf_handle_mbx_msg drops a message only when count >= 1024).
** Property: queue n link-status messages from an empty ARQ at any start
** position, then run hclgevf_mbx_async_handler once:
**   - min(n, 1024) messages are accepted and every accepted one is
**     dispatched (one update_link_status each),
**   - afterwards the ARQ is empty (count == 0), so the next message is
**     accepted again.
** Reading the code: with exactly 1024 queued, tail wraps onto head, and the
** async handler's `while (tail != head)` sees an empty queue: nothing is
** dispatched and count stays 1024, so every later async message (link
** changes, reset assertions) is dropped until the next ARQ re-init.
** Expected red at n == 1024 (and above). */
#include "hns3vf_harness.h"

#define CAP HCLGE_MBX_MAX_ARQ_MSG_NUM

static void prop (hegel_testcase *tc)
{
  struct hclgevf_dev *hdev = vf_setup (tc, 8, 0);
  u32 start = (u32) hegel_draw_int (tc, 0, CAP - 1);
  hdev->arq.head = hdev->arq.tail = start;
  int n;
  if (hegel_draw_bool (tc))
    n = CAP + hegel_draw_int (tc, -3, 3);       /* around the capacity */
  else
    n = hegel_draw_int (tc, 0, CAP + 40);
  char buf[96];
  snprintf (buf, sizeof buf, "ARQ start=%u, %d messages queued", start, n);
  hegel_note (tc, buf);

  struct hclge_mbx_pf_to_vf_cmd req;
  memset (&req, 0, sizeof req);
  req.msg.code = cpu_to_le16 (HCLGE_MBX_LINK_STAT_CHANGE);
  for (int i = 0; i < n; i++) {
    u16 link = (u16) (i & 1);
    memcpy (req.msg.msg_data, &link, 2);
    hclgevf_handle_mbx_msg (hdev, &req);
  }
  int accepted = n < CAP ? n : CAP;
  HEGEL_ASSERT (atomic_read (&hdev->arq.count) == accepted, "count %d after %d msgs, expected %d",
                atomic_read (&hdev->arq.count), n, accepted);

  vf_nevents = 0;
  hclgevf_mbx_async_handler (hdev);

  int dispatched = vf_count_events (VF_EV_LINK);
  HEGEL_ASSERT (dispatched == accepted, "%d of %d accepted messages dispatched",
                dispatched, accepted);
  HEGEL_ASSERT (atomic_read (&hdev->arq.count) == 0, "count %d after the async handler ran",
                atomic_read (&hdev->arq.count));
}

int main (void)
{
  hegel_run_test_n (prop, 300);
  return 0;
}
