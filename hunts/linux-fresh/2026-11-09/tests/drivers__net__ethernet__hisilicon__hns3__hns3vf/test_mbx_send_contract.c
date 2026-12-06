/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract of hclgevf_send_mbx_msg outside the wait path:
**   - send_msg == NULL -> -EINVAL, nothing sent, nothing locked;
**   - need_resp == false -> exactly one command with opcode MBX_VF_TO_PF,
**     the message bytes verbatim, no NEED_RESP, no mutex, no waiting, the
**     response bookkeeping (match_id, flags, additional_info) untouched, and
**     the command queue's status returned as is;
**   - need_resp == true with a failing command queue -> that status, the
**     mutex released, no waiting. */
#include "hns3vf_harness.h"

static int st;
static struct hclge_mbx_vf_to_pf_cmd seen;

static int fw_model (struct hclgevf_hw *hw, struct hclge_desc *desc, int num)
{
  memcpy (&seen, desc->data, sizeof seen);
  HEGEL_ASSERT (le16_to_cpu (desc->opcode) == HCLGEVF_OPC_MBX_VF_TO_PF,
                "opcode %#x", le16_to_cpu (desc->opcode));
  HEGEL_ASSERT (num == 1, "%d descriptors", num);
  return st;
}

static void prop (hegel_testcase *tc)
{
  struct hclgevf_dev *hdev = vf_setup (tc, 4, 0);
  vf_cmd_send_hook = fw_model;
  int mode = hegel_draw_int (tc, 0, 2);
  st = hegel_draw_bool (tc) ? 0 : -hegel_draw_int (tc, 1, 200);

  /* arbitrary response bookkeeping, which async sends must not touch */
  struct hclgevf_mbx_resp_status *r = &hdev->mbx_resp;
  r->match_id = (u16) hegel_draw_int (tc, 0, 0xffff);
  r->received_resp = hegel_draw_bool (tc);
  r->resp_status = hegel_draw_int (tc, -200, 0);
  r->origin_mbx_msg = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  hegel_draw_bytes (tc, 8, 8, r->additional_info, 8);
  struct hclgevf_mbx_resp_status snap = *r;

  struct hclge_vf_to_pf_msg send;
  hegel_draw_bytes (tc, sizeof send, sizeof send, (uint8_t *) &send, sizeof send);
  u8 out[8];
  memset (out, 0xa5, sizeof out);

  char buf[64];
  snprintf (buf, sizeof buf, "mode=%d cmd status=%d", mode, st);
  hegel_note (tc, buf);

  if (mode == 0) {
    int ret = hclgevf_send_mbx_msg (hdev, NULL, hegel_draw_bool (tc), out, 8);
    HEGEL_ASSERT (ret == -EINVAL, "NULL msg returned %d", ret);
    HEGEL_ASSERT (vf_cmd_sends == 0, "NULL msg sent %d commands", vf_cmd_sends);
    HEGEL_ASSERT (shim_mutex_locks == 0, "NULL msg took the mutex");
  } else if (mode == 1) {
    int ret = hclgevf_send_mbx_msg (hdev, &send, false, out, 8);
    HEGEL_ASSERT (ret == st, "async send returned %d, queue said %d", ret, st);
    HEGEL_ASSERT (vf_cmd_sends == 1, "%d commands", vf_cmd_sends);
    HEGEL_ASSERT (!(seen.mbx_need_resp & 1), "async send with NEED_RESP");
    HEGEL_ASSERT (memcmp (&seen.msg, &send, sizeof send) == 0, "message not verbatim");
    HEGEL_ASSERT (shim_mutex_locks == 0 && shim_usleeps == 0, "async send locked or waited");
    HEGEL_ASSERT (snap.match_id == r->match_id && snap.received_resp == r->received_resp
                  && snap.resp_status == r->resp_status && snap.origin_mbx_msg == r->origin_mbx_msg
                  && memcmp (snap.additional_info, r->additional_info, 8) == 0,
                  "async send changed mbx_resp");
  } else {
    if (st == 0)
      st = -EIO;
    int ret = hclgevf_send_mbx_msg (hdev, &send, true, out, 8);
    HEGEL_ASSERT (ret == st, "failing sync send returned %d, queue said %d", ret, st);
    HEGEL_ASSERT (r->mbx_mutex.locked == 0, "mutex left at depth %d", r->mbx_mutex.locked);
    HEGEL_ASSERT (shim_usleeps == 0, "waited %d times for a request never sent", shim_usleeps);
  }
  for (int i = 0; i < 8; i++)
    HEGEL_ASSERT (out[i] == 0xa5, "resp_data[%d] written without a response", i);
}

int main (void)
{
  hegel_run_test_n (prop, 500);
  return 0;
}
