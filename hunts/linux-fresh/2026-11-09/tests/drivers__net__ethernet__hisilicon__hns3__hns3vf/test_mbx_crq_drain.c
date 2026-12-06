/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hclgevf_mbx_handler drains the CRQ from next_to_use up to the hardware
** tail.  Property (model): for any ring size, start position and mix of
** valid / invalid (no OUTVLD) descriptors with any codes,
**   - next_to_use ends at the tail and the head register is written with it,
**   - every consumed descriptor's flag is cleared, the others untouched,
**   - exactly the valid async messages are queued to the ARQ, in order,
**     byte for byte, each with one mailbox-task schedule,
**   - nothing else (ASan) is touched. */
#include "hns3vf_harness.h"

#define MAXQ 64

static void prop (hegel_testcase *tc)
{
  int desc_num = hegel_draw_int (tc, 1, MAXQ);
  int ntu = hegel_draw_int (tc, 0, desc_num - 1);
  int n = hegel_draw_int (tc, 0, desc_num - 1);
  struct hclgevf_dev *hdev = vf_setup (tc, desc_num, ntu);

  /* fill the whole ring with junk first, so untouched slots are visible */
  for (int i = 0; i < desc_num; i++) {
    struct hclge_desc *d = &hdev->hw.hw.cmq.crq.desc[i];
    memset (d, 0x5a, sizeof *d);
  }

  struct hclge_mbx_pf_to_vf_cmd reqs[MAXQ];
  int valid[MAXQ];
  int expect_q = 0;
  int qidx[MAXQ];
  for (int i = 0; i < n; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    vf_draw_pf_msg (tc, &reqs[i], 0);
    valid[i] = hegel_draw_bool (tc);
    hegel_stop_span (tc, 0);
    vf_put_crq ((ntu + i) % desc_num, &reqs[i], valid[i]);
    if (valid[i] && vf_is_async_code (le16_to_cpu (reqs[i].msg.code)))
      qidx[expect_q++] = i;
  }
  u32 tail = (u32) ((ntu + n) % desc_num);
  vf_set_crq_tail (tail);

  struct hclge_desc before[MAXQ];
  memcpy (before, hdev->hw.hw.cmq.crq.desc, sizeof (struct hclge_desc) * (size_t) desc_num);

  char buf[128];
  snprintf (buf, sizeof buf, "desc_num=%d ntu=%d n=%d tail=%u queued=%d",
            desc_num, ntu, n, tail, expect_q);
  hegel_note (tc, buf);

  hclgevf_mbx_handler (hdev);

  HEGEL_ASSERT (hdev->hw.hw.cmq.crq.next_to_use == (int) tail,
                "next_to_use %d, tail %u", hdev->hw.hw.cmq.crq.next_to_use, tail);
  HEGEL_ASSERT (vf_get_crq_head () == tail, "head register %u, tail %u",
                vf_get_crq_head (), tail);
  for (int s = 0; s < desc_num; s++) {
    int consumed = ((s - ntu + desc_num) % desc_num) < n;
    struct hclge_desc *d = &hdev->hw.hw.cmq.crq.desc[s];
    if (consumed)
      HEGEL_ASSERT (d->flag == 0, "slot %d consumed but flag %#x", s, d->flag);
    else
      HEGEL_ASSERT (memcmp (d, &before[s], sizeof *d) == 0, "slot %d not consumed but changed", s);
  }
  HEGEL_ASSERT (atomic_read (&hdev->arq.count) == expect_q, "arq.count %d, expected %d",
                atomic_read (&hdev->arq.count), expect_q);
  HEGEL_ASSERT (hdev->arq.tail == (u32) expect_q, "arq.tail %u, expected %d",
                hdev->arq.tail, expect_q);
  HEGEL_ASSERT (hdev->arq.head == 0, "arq.head moved to %u", hdev->arq.head);
  HEGEL_ASSERT (vf_count_events (VF_EV_MBX_SCHED) == expect_q, "%d task schedules for %d msgs",
                vf_count_events (VF_EV_MBX_SCHED), expect_q);
  for (int k = 0; k < expect_q; k++)
    HEGEL_ASSERT (memcmp (hdev->arq.msg_q[k], &reqs[qidx[k]].msg,
                          HCLGE_MBX_MAX_ARQ_MSG_SIZE * sizeof (u16)) == 0,
                  "ARQ entry %d differs from CRQ message %d", k, qidx[k]);
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
