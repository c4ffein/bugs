/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* match_id exists so that "if the match_id is right, VF get the right
** response, or ignore the response" (hclgevf_handle_mbx_response).
** Property: when the CRQ holds the matching response for the pending
** request and a stale response (nonzero match_id of an older request, other
** status and data) in either order, hclgevf_send_mbx_msg returns the
** matching response's verdict and data.
** Reading the code: a non-matching response is "ignored" only for the
** received_resp flag; origin_mbx_msg, resp_status and additional_info are
** overwritten unconditionally before the match_id check, so a stale reply
** processed after the right one replaces its data.  Expected red with
** order = right-then-stale (green the other way round). */
#include "hns3vf_harness.h"

static struct {
  int stale_first;
  u16 stale_mid, stale_status, good_status;
  u8 good[HCLGE_MBX_MAX_RESP_DATA_SIZE], stale[HCLGE_MBX_MAX_RESP_DATA_SIZE];
  int stale_code_other;
} sc;

static int fw_model (struct hclgevf_hw *hw, struct hclge_desc *desc, int num)
{
  struct hclge_mbx_vf_to_pf_cmd *req = (struct hclge_mbx_vf_to_pf_cmd *) desc->data;
  u16 mid = le16_to_cpu (req->match_id);
  struct hclge_mbx_pf_to_vf_cmd r[2];
  u16 scode = (u16) (sc.stale_code_other ? (req->msg.code + 1) & 0xff : req->msg.code);
  struct hclge_mbx_pf_to_vf_cmd good, stale;
  vf_make_resp (&good, req->msg.code, req->msg.subcode, sc.good_status, mid, sc.good);
  vf_make_resp (&stale, scode, req->msg.subcode, sc.stale_status, sc.stale_mid, sc.stale);
  r[0] = sc.stale_first ? stale : good;
  r[1] = sc.stale_first ? good : stale;
  vf_deliver (r, 2);
  return 0;
}

static void prop (hegel_testcase *tc)
{
  struct hclgevf_dev *hdev = vf_setup (tc, 4, 0);
  u16 m0 = (u16) hegel_draw_int (tc, 1, 0xfffe);       /* no wrap: next is m0 + 1 */
  hdev->mbx_resp.match_id = m0;
  u16 cur = (u16) (m0 + 1);

  memset (&sc, 0, sizeof sc);
  sc.stale_first = hegel_draw_bool (tc);
  sc.stale_mid = (u16) hegel_draw_int (tc, 1, 0xffff);
  hegel_assume (tc, sc.stale_mid != cur);
  sc.good_status = hegel_draw_bool (tc) ? 0 : (u16) hegel_draw_int (tc, 1, 200);
  sc.stale_status = hegel_draw_bool (tc) ? 0 : (u16) hegel_draw_int (tc, 1, 200);
  sc.stale_code_other = hegel_draw_bool (tc);
  hegel_draw_bytes (tc, 8, 8, sc.good, 8);
  hegel_draw_bytes (tc, 8, 8, sc.stale, 8);
  /* the stale reply must be distinguishable from the good one */
  hegel_assume (tc, sc.good_status != sc.stale_status || sc.stale_code_other
                    || memcmp (sc.good, sc.stale, 8) != 0);

  struct hclge_vf_to_pf_msg send;
  memset (&send, 0, sizeof send);
  send.code = (u8) hegel_draw_int (tc, 0, 255);
  send.subcode = (u8) hegel_draw_int (tc, 0, 255);
  u8 out[8];
  memset (out, 0, sizeof out);

  char buf[160];
  snprintf (buf, sizeof buf, "order=%s match cur=%u stale=%u status good=%u stale=%u",
            sc.stale_first ? "stale,good" : "good,stale", cur, sc.stale_mid,
            sc.good_status, sc.stale_status);
  hegel_note (tc, buf);

  vf_cmd_send_hook = fw_model;
  int ret = hclgevf_send_mbx_msg (hdev, &send, true, out, sizeof out);

  int want = sc.good_status ? -(int) sc.good_status : 0;
  HEGEL_ASSERT (ret == want, "returned %d, the matching response says %d", ret, want);
  if (want == 0)
    HEGEL_ASSERT (memcmp (out, sc.good, 8) == 0, "resp_data is not the matching response's data");
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
