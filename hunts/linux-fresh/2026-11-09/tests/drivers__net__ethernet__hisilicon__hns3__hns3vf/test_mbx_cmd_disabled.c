/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* While the command queue is disabled (HCLGE_COMM_STATE_CMD_DISABLE, set
** around resets: "vf crq need init"), the mailbox must leave its queues
** alone.  Properties, for any pending CRQ contents and ARQ fill:
**   - hclgevf_mbx_handler consumes nothing: next_to_use, descriptors and
**     the ARQ are unchanged;
**   - hclgevf_mbx_async_handler dispatches nothing and leaves head/count;
**   - a synchronous hclgevf_send_mbx_msg returns -EIO without waiting the
**     full timeout (the wait loop checks the flag first);
**   - clearing the flag afterwards lets the handler drain everything. */
#include "hns3vf_harness.h"

static int fw_ok (struct hclgevf_hw *hw, struct hclge_desc *desc, int num) { return 0; }

static void prop (hegel_testcase *tc)
{
  int desc_num = hegel_draw_int (tc, 2, 32);
  int ntu = hegel_draw_int (tc, 0, desc_num - 1);
  struct hclgevf_dev *hdev = vf_setup (tc, desc_num, ntu);
  int n = hegel_draw_int (tc, 0, desc_num - 1);
  struct hclge_mbx_pf_to_vf_cmd req;
  for (int i = 0; i < n; i++) {
    vf_draw_pf_msg (tc, &req, 0);
    vf_put_crq ((ntu + i) % desc_num, &req, 1);
  }
  u32 tail = (u32) ((ntu + n) % desc_num);
  vf_set_crq_tail (tail);
  int queued = hegel_draw_int (tc, 0, 10);
  memset (&req, 0, sizeof req);
  req.msg.code = cpu_to_le16 (HCLGE_MBX_LINK_STAT_CHANGE);
  for (int i = 0; i < queued; i++)
    hclgevf_handle_mbx_msg (hdev, &req);
  char buf[96];
  snprintf (buf, sizeof buf, "desc_num=%d ntu=%d pending=%d arq=%d", desc_num, ntu, n, queued);
  hegel_note (tc, buf);

  set_bit (HCLGE_COMM_STATE_CMD_DISABLE, &hdev->hw.hw.comm_state);
  struct hclge_desc *snap = hegel_alloc (tc, sizeof (struct hclge_desc) * (size_t) desc_num);
  memcpy (snap, hdev->hw.hw.cmq.crq.desc, sizeof (struct hclge_desc) * (size_t) desc_num);
  u32 arq_head = hdev->arq.head, arq_tail = hdev->arq.tail;
  vf_nevents = 0;

  hclgevf_mbx_handler (hdev);
  HEGEL_ASSERT (n == 0 || hdev->hw.hw.cmq.crq.next_to_use == ntu,
                "disabled: next_to_use moved %d -> %d", ntu, hdev->hw.hw.cmq.crq.next_to_use);
  HEGEL_ASSERT (memcmp (snap, hdev->hw.hw.cmq.crq.desc,
                        sizeof (struct hclge_desc) * (size_t) desc_num) == 0,
                "disabled: CRQ descriptors changed");
  HEGEL_ASSERT (hdev->arq.tail == arq_tail && atomic_read (&hdev->arq.count) == queued,
                "disabled: messages queued to the ARQ");

  hclgevf_mbx_async_handler (hdev);
  HEGEL_ASSERT (vf_nevents == 0, "disabled: %d callbacks from the async handler", vf_nevents);
  HEGEL_ASSERT (hdev->arq.head == arq_head && atomic_read (&hdev->arq.count) == queued,
                "disabled: ARQ drained");

  struct hclge_vf_to_pf_msg send;
  memset (&send, 0, sizeof send);
  vf_cmd_send_hook = fw_ok;
  shim_usleeps = 0;
  int ret = hclgevf_send_mbx_msg (hdev, &send, true, NULL, 0);
  HEGEL_ASSERT (ret == -EIO, "disabled: sync send returned %d", ret);
  HEGEL_ASSERT (shim_usleeps == 0, "disabled: waited %d times", shim_usleeps);

  clear_bit (HCLGE_COMM_STATE_CMD_DISABLE, &hdev->hw.hw.comm_state);
  hclgevf_mbx_handler (hdev);
  HEGEL_ASSERT (hdev->hw.hw.cmq.crq.next_to_use == (int) tail, "re-enabled: next_to_use %d, tail %u",
                hdev->hw.hw.cmq.crq.next_to_use, tail);
}

int main (void)
{
  hegel_run_test_n (prop, 500);
  return 0;
}
