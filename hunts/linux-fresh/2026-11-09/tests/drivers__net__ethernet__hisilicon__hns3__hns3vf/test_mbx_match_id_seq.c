/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hclgevf_reset_mbx_resp_status: "Update match_id and ensure the value of
** match_id is not zero".  Property (contract): over a run of synchronous
** requests interleaved with asynchronous ones, each answered correctly by
** the PF model, every synchronous request carries match_id = the device's
** counter + 1 (mod 2^16, 0 skipped), never 0 (the counter also moves once
** more when the answer is consumed); asynchronous requests carry match_id 0,
** no NEED_RESP, and leave the counter alone; every call returns 0; the
** response bookkeeping is cleared after each answered request; and the
** CRQ pointer tracks every posted response. */
#include "hns3vf_harness.h"

static u16 seen_mid;
static u8 seen_need;
static int answer;

static int fw_model (struct hclgevf_hw *hw, struct hclge_desc *desc, int num)
{
  struct hclge_mbx_vf_to_pf_cmd *req = (struct hclge_mbx_vf_to_pf_cmd *) desc->data;
  seen_mid = le16_to_cpu (req->match_id);
  seen_need = req->mbx_need_resp;
  if (answer) {
    static const u8 zero[HCLGE_MBX_MAX_RESP_DATA_SIZE];
    struct hclge_mbx_pf_to_vf_cmd r;
    vf_make_resp (&r, req->msg.code, req->msg.subcode, 0, seen_mid, zero);
    vf_deliver (&r, 1);
  }
  return 0;
}

static void prop (hegel_testcase *tc)
{
  int desc_num = hegel_draw_int (tc, 2, 8);
  struct hclgevf_dev *hdev = vf_setup (tc, desc_num, 0);
  u16 m = hegel_draw_bool (tc) ? (u16) hegel_draw_int (tc, 0xfff0, 0xffff)
                                : (u16) hegel_draw_int (tc, 0, 0xffff);
  hdev->mbx_resp.match_id = m;
  vf_cmd_send_hook = fw_model;
  int k = hegel_draw_int (tc, 1, 40);
  int posted = 0;
  for (int i = 0; i < k; i++) {
    int sync = hegel_draw_int (tc, 0, 3) != 0;
    struct hclge_vf_to_pf_msg send;
    memset (&send, 0, sizeof send);
    send.code = (u8) hegel_draw_int (tc, 0, 255);
    send.subcode = (u8) hegel_draw_int (tc, 0, 255);
    answer = sync;
    u16 before = hdev->mbx_resp.match_id;
    int ret = hclgevf_send_mbx_msg (hdev, &send, sync, NULL, 0);
    HEGEL_ASSERT (ret == 0, "request %d (sync=%d) returned %d", i, sync, ret);
    if (sync) {
      u16 want = (u16) (before + 1) ? (u16) (before + 1) : 1;
      HEGEL_ASSERT (seen_mid == want && seen_mid != 0,
                    "request %d: match_id %u after %u, expected %u", i, seen_mid, before, want);
      HEGEL_ASSERT (seen_need & 1, "request %d: sync without NEED_RESP", i);
      HEGEL_ASSERT (!hdev->mbx_resp.received_resp && hdev->mbx_resp.resp_status == 0
                    && hdev->mbx_resp.origin_mbx_msg == 0,
                    "request %d: response bookkeeping not cleared", i);
      posted++;
    } else {
      HEGEL_ASSERT (seen_mid == 0, "request %d: async with match_id %u", i, seen_mid);
      HEGEL_ASSERT (!(seen_need & 1), "request %d: async with NEED_RESP", i);
      HEGEL_ASSERT (hdev->mbx_resp.match_id == before, "request %d: async moved match_id", i);
    }
    HEGEL_ASSERT (hdev->hw.hw.cmq.crq.next_to_use == posted % desc_num,
                  "request %d: CRQ next_to_use %d, expected %d", i,
                  hdev->hw.hw.cmq.crq.next_to_use, posted % desc_num);
  }
  HEGEL_ASSERT (hdev->mbx_resp.mbx_mutex.locked == 0, "mutex depth %d at the end",
                hdev->mbx_resp.mbx_mutex.locked);
}

int main (void)
{
  hegel_run_test_n (prop, 500);
  return 0;
}
