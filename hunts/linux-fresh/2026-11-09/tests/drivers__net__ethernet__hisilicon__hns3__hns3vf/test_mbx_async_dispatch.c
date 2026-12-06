/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hclgevf_mbx_async_handler decodes the queued PF -> VF messages.
** Property (model): starting from an empty ARQ at any ring position
** (wrap-around included), queue up to 40 async messages through
** hclgevf_handle_mbx_msg, run the async handler, and compare with a model
** decoding of each message (hclge_mbx.h's packed layouts):
**   LINK_STAT_CHANGE -> update_speed_duplex(speed, duplex) then
**                       update_link_status(link_status); flag bit 0 sets
**                       PF_PUSH_LINK_STATUS
**   LINK_STAT_MODE   -> idx != 0 ? mac.supported : mac.advertising = mode
**   ASSERTING_RESET  -> reset_pending |= BIT(type), RESET_PENDING, schedule
**   PUSH_VLAN_INFO   -> update_port_base_vlan_info(state, the 8 bytes)
**   PUSH_PROMISC     -> nothing observable
** and the queue ends empty (head == tail, count == 0). */
#include "hns3vf_harness.h"

#define MAXN 40

static u16 rd16 (const u8 *p) { u16 v; memcpy (&v, p, 2); return v; }
static u32 rd32 (const u8 *p) { u32 v; memcpy (&v, p, 4); return v; }
static u64 rd64 (const u8 *p) { u64 v; memcpy (&v, p, 8); return v; }

static void prop (hegel_testcase *tc)
{
  struct hclgevf_dev *hdev = vf_setup (tc, 8, 0);
  u32 start = (u32) hegel_draw_int (tc, 0, HCLGE_MBX_MAX_ARQ_MSG_NUM - 1);
  hdev->arq.head = hdev->arq.tail = start;
  int n = hegel_draw_int (tc, 0, MAXN);

  struct hclge_mbx_pf_to_vf_cmd reqs[MAXN];
  for (int i = 0; i < n; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    memset (&reqs[i], 0, sizeof reqs[i]);
    u16 code = vf_async_codes[hegel_draw_int (tc, 0, VF_N_ASYNC_CODES - 1)];
    reqs[i].msg.code = cpu_to_le16 (code);
    hegel_draw_bytes (tc, HCLGE_MBX_MAX_MSG_SIZE, HCLGE_MBX_MAX_MSG_SIZE,
                      reqs[i].msg.msg_data, HCLGE_MBX_MAX_MSG_SIZE);
    if (code == HCLGE_MBX_ASSERTING_RESET) {
      u16 rt = (u16) hegel_draw_int (tc, 0, HNAE3_MAX_RESET - 1);
      memcpy (reqs[i].msg.msg_data, &rt, 2);
    }
    hegel_stop_span (tc, 0);
    hclgevf_handle_mbx_msg (hdev, &reqs[i]);
  }
  char buf[96];
  snprintf (buf, sizeof buf, "ARQ start=%u n=%d", start, n);
  hegel_note (tc, buf);

  /* model */
  struct vf_event want[3 * MAXN];
  int nwant = 0;
  unsigned long want_pending = 0, want_state = 0;
  u64 want_supported = 0, want_advertising = 0;
  for (int i = 0; i < n; i++) {
    const u8 *p = reqs[i].msg.msg_data;
    switch (le16_to_cpu (reqs[i].msg.code)) {
    case HCLGE_MBX_LINK_STAT_CHANGE:
      memset (&want[nwant], 0, sizeof want[nwant]);
      want[nwant].kind = VF_EV_SPEED;
      want[nwant].a = rd32 (p + 2);
      want[nwant].b = (u8) rd16 (p + 6);
      nwant++;
      memset (&want[nwant], 0, sizeof want[nwant]);
      want[nwant].kind = VF_EV_LINK;
      want[nwant].a = rd16 (p);
      nwant++;
      if (p[8] & HCLGE_MBX_PUSH_LINK_STATUS_EN)
        want_state |= BIT (HCLGEVF_STATE_PF_PUSH_LINK_STATUS);
      break;
    case HCLGE_MBX_LINK_STAT_MODE:
      if (rd16 (p))
        want_supported = rd64 (p + 2);
      else
        want_advertising = rd64 (p + 2);
      break;
    case HCLGE_MBX_ASSERTING_RESET:
      want_pending |= BIT (rd16 (p));
      memset (&want[nwant], 0, sizeof want[nwant]);
      want[nwant].kind = VF_EV_RESET_SCHED;
      nwant++;
      break;
    case HCLGE_MBX_PUSH_VLAN_INFO:
      memset (&want[nwant], 0, sizeof want[nwant]);
      want[nwant].kind = VF_EV_VLAN;
      want[nwant].a = rd16 (p);
      memcpy (&want[nwant].vlan, p, sizeof want[nwant].vlan);
      nwant++;
      break;
    default:
      break;
    }
  }

  vf_nevents = 0;                       /* drop the MBX_SCHED events of queuing */
  hclgevf_mbx_async_handler (hdev);

  HEGEL_ASSERT (hdev->arq.head == hdev->arq.tail, "ARQ not drained: head %u tail %u",
                hdev->arq.head, hdev->arq.tail);
  HEGEL_ASSERT (atomic_read (&hdev->arq.count) == 0, "arq.count %d after drain",
                atomic_read (&hdev->arq.count));
  HEGEL_ASSERT (vf_nevents == nwant, "%d callbacks, model expects %d", vf_nevents, nwant);
  for (int i = 0; i < nwant; i++) {
    struct vf_event *g = &vf_events[i], *w = &want[i];
    HEGEL_ASSERT (g->kind == w->kind, "callback %d: kind %d, expected %d", i, g->kind, w->kind);
    HEGEL_ASSERT (g->a == w->a && g->b == w->b, "callback %d (kind %d): args (%u,%u), expected (%u,%u)",
                  i, w->kind, g->a, g->b, w->a, w->b);
    if (w->kind == VF_EV_VLAN)
      HEGEL_ASSERT (memcmp (&g->vlan, &w->vlan, sizeof g->vlan) == 0,
                    "callback %d: vlan info differs", i);
  }
  HEGEL_ASSERT (hdev->reset_pending == want_pending, "reset_pending %#lx, expected %#lx",
                hdev->reset_pending, want_pending);
  HEGEL_ASSERT (!!test_bit (HCLGEVF_RESET_PENDING, &hdev->reset_state) == (want_pending != 0),
                "RESET_PENDING bit %d, expected %d",
                test_bit (HCLGEVF_RESET_PENDING, &hdev->reset_state), want_pending != 0);
  HEGEL_ASSERT (hdev->state == want_state, "state %#lx, expected %#lx", hdev->state, want_state);
  HEGEL_ASSERT (hdev->hw.mac.supported == want_supported, "mac.supported %#llx, expected %#llx",
                hdev->hw.mac.supported, want_supported);
  HEGEL_ASSERT (hdev->hw.mac.advertising == want_advertising,
                "mac.advertising %#llx, expected %#llx",
                hdev->hw.mac.advertising, want_advertising);
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
