/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hclgevf_send_mbx_msg(need_resp = true) against a firmware model: the
** command-queue stub captures the request and, per the drawn scenario,
** posts a PF response to the CRQ and runs the mailbox interrupt handler
** (the response arrives while the VF waits).  Model of the documented
** contract (hclgevf_get_mbx_resp's comment and code):
**   send fails            -> that status
**   resp_len > 8          -> -EINVAL, resp_data untouched
**   no response, or one whose nonzero match_id is not the request's
**                         -> -EIO after the full wait, resp_data untouched
**   response status s!=0  -> -s, resp_data untouched
**   status 0              -> resp_data[0..resp_len) = the response data,
**                            the rest untouched; 0 if code and subcode echo
**                            the request, else -EIO
** plus: the request carries NEED_RESP, the new nonzero match_id and the
** message bytes; the mutex is held during the send and released after. */
#include "hns3vf_harness.h"

static struct {
  int send_status, reply, code_ok, sub_ok, match_mode;
  u16 status, wrong_match, code_delta, sub_delta;
  u8 data[HCLGE_MBX_MAX_RESP_DATA_SIZE];
  /* observed */
  int calls;
  u16 opcode, match_id;
  u8 need_resp;
  int lock_depth;
  struct hclge_vf_to_pf_msg msg;
} sc;

static int fw_model (struct hclgevf_hw *hw, struct hclge_desc *desc, int num)
{
  struct hclge_mbx_vf_to_pf_cmd *req = (struct hclge_mbx_vf_to_pf_cmd *) desc->data;
  sc.calls++;
  sc.opcode = le16_to_cpu (desc->opcode);
  sc.match_id = le16_to_cpu (req->match_id);
  sc.need_resp = req->mbx_need_resp;
  sc.lock_depth = vf_fx.hdev->mbx_resp.mbx_mutex.locked;
  memcpy (&sc.msg, &req->msg, sizeof sc.msg);
  if (sc.send_status)
    return sc.send_status;
  if (sc.reply) {
    struct hclge_mbx_pf_to_vf_cmd r;
    u16 code = (u16) ((req->msg.code + (sc.code_ok ? 0 : sc.code_delta)) & 0xff);
    u16 sub = (u16) ((req->msg.subcode + (sc.sub_ok ? 0 : sc.sub_delta)) & 0xff);
    u16 mid = sc.match_mode == 0 ? sc.match_id : sc.match_mode == 1 ? 0 : sc.wrong_match;
    vf_make_resp (&r, code, sub, sc.status, mid, sc.data);
    vf_deliver (&r, 1);
  }
  return 0;
}

static const int send_statuses[] = { 0, 0, 0, -EIO, -EBUSY, -ETIMEDOUT };

static void prop (hegel_testcase *tc)
{
  struct hclgevf_dev *hdev = vf_setup (tc, hegel_draw_int (tc, 2, 16), 0);
  hdev->hw.hw.cmq.crq.next_to_use = hegel_draw_int (tc, 0, vf_fx.desc_num - 1);
  vf_set_crq_tail ((u32) hdev->hw.hw.cmq.crq.next_to_use);
  u16 m0 = (u16) hegel_draw_int (tc, 0, 0xffff);
  hdev->mbx_resp.match_id = m0;
  u16 expect_mid = (u16) (m0 + 1) ? (u16) (m0 + 1) : HCLGEVF_MBX_MATCH_ID_START;

  memset (&sc, 0, sizeof sc);
  sc.send_status = send_statuses[hegel_draw_int (tc, 0, 5)];
  sc.reply = hegel_draw_int (tc, 0, 4) != 0;
  sc.code_ok = hegel_draw_int (tc, 0, 3) != 0;
  sc.sub_ok = hegel_draw_int (tc, 0, 3) != 0;
  sc.code_delta = (u16) hegel_draw_int (tc, 1, 255);
  sc.sub_delta = (u16) hegel_draw_int (tc, 1, 255);
  sc.match_mode = hegel_draw_int (tc, 0, 2);
  if (sc.match_mode == 2) {
    sc.wrong_match = (u16) hegel_draw_int (tc, 1, 0xffff);
    hegel_assume (tc, sc.wrong_match != expect_mid);
  }
  sc.status = hegel_draw_bool (tc) ? 0 : (u16) hegel_draw_int (tc, 1, 0xffff);
  hegel_draw_bytes (tc, sizeof sc.data, sizeof sc.data, sc.data, sizeof sc.data);

  struct hclge_vf_to_pf_msg send;
  hegel_draw_bytes (tc, sizeof send, sizeof send, (uint8_t *) &send, sizeof send);
  u16 resp_len = (u16) hegel_draw_int (tc, 0, 12);
  int use_buf = hegel_draw_int (tc, 0, 4) != 0;
  u8 out[16];
  memset (out, 0xa5, sizeof out);

  char buf[256];
  snprintf (buf, sizeof buf, "send_status=%d reply=%d code_ok=%d sub_ok=%d match_mode=%d "
            "status=%u resp_len=%u buf=%d m0=%u", sc.send_status, sc.reply, sc.code_ok,
            sc.sub_ok, sc.match_mode, sc.status, resp_len, use_buf, m0);
  hegel_note (tc, buf);

  vf_cmd_send_hook = fw_model;
  int ret = hclgevf_send_mbx_msg (hdev, &send, true, use_buf ? out : NULL, resp_len);

  int want, copied = 0;
  if (sc.send_status)
    want = sc.send_status;
  else if (resp_len > HCLGE_MBX_MAX_RESP_DATA_SIZE)
    want = -EINVAL;
  else if (!sc.reply || sc.match_mode == 2)
    want = -EIO;
  else if (sc.status)
    want = -(int) sc.status;
  else {
    copied = use_buf;
    want = (sc.code_ok && sc.sub_ok) ? 0 : -EIO;
  }

  HEGEL_ASSERT (ret == want, "returned %d, model %d", ret, want);
  HEGEL_ASSERT (sc.calls == 1, "%d command sends", sc.calls);
  HEGEL_ASSERT (sc.opcode == HCLGEVF_OPC_MBX_VF_TO_PF, "opcode %#x", sc.opcode);
  HEGEL_ASSERT (sc.need_resp & BIT (HCLGE_MBX_NEED_RESP_B), "NEED_RESP not set");
  HEGEL_ASSERT (sc.match_id == expect_mid && sc.match_id != 0,
                "request match_id %u, expected %u (previous %u)", sc.match_id, expect_mid, m0);
  HEGEL_ASSERT (memcmp (&sc.msg, &send, sizeof send) == 0, "message bytes not copied verbatim");
  HEGEL_ASSERT (sc.lock_depth == 1, "mbx_mutex depth %d during the send", sc.lock_depth);
  HEGEL_ASSERT (hdev->mbx_resp.mbx_mutex.locked == 0, "mbx_mutex left at depth %d",
                hdev->mbx_resp.mbx_mutex.locked);
  for (int i = 0; i < (int) sizeof out; i++) {
    if (copied && i < resp_len)
      HEGEL_ASSERT (out[i] == sc.data[i], "resp_data[%d] = %#x, response had %#x",
                    i, out[i], sc.data[i]);
    else
      HEGEL_ASSERT (out[i] == 0xa5, "resp_data[%d] written (%#x) though not part of the reply",
                    i, out[i]);
  }
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
