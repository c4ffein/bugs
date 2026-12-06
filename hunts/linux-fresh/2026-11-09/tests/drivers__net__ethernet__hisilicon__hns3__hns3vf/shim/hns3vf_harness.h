/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Test harness for drivers/net/ethernet/hisilicon/hns3/hns3vf/hclgevf_mbx.c:
** includes the kernel file (so its static helpers are reachable), provides
** the functions it calls from hclgevf_main.c and hns3_common as recording
** stubs, and builds a VF device fixture: a zeroed hclgevf_dev, a CRQ ring of
** descriptors, and a fake BAR whose CRQ tail register the tests set.
** Include exactly once, first, in each test file. */
#ifndef HNS3VF_HARNESS_H
#define HNS3VF_HARNESS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hegel_c.h"

#include "hclgevf_mbx.c"

/* ---- recording stubs for what hclgevf_mbx.c calls outside itself ---- */
#define VF_MAX_EVENTS 4096

enum vf_ev_kind { VF_EV_SPEED, VF_EV_LINK, VF_EV_RESET_SCHED, VF_EV_VLAN, VF_EV_MBX_SCHED };

struct vf_event {
  enum vf_ev_kind kind;
  u32 a, b;                                  /* speed,duplex | link | state */
  struct hclge_mbx_port_base_vlan vlan;
};

static struct vf_event vf_events[VF_MAX_EVENTS];
static int vf_nevents;

static void vf_record (enum vf_ev_kind k, u32 a, u32 b,
                       const struct hclge_mbx_port_base_vlan *v)
{
  if (vf_nevents >= VF_MAX_EVENTS)
    return;
  vf_events[vf_nevents].kind = k;
  vf_events[vf_nevents].a = a;
  vf_events[vf_nevents].b = b;
  if (v)
    memcpy (&vf_events[vf_nevents].vlan, v, sizeof *v);
  else
    memset (&vf_events[vf_nevents].vlan, 0, sizeof vf_events[vf_nevents].vlan);
  vf_nevents++;
}

void hclgevf_update_speed_duplex (struct hclgevf_dev *hdev, u32 speed, u8 duplex)
{
  vf_record (VF_EV_SPEED, speed, duplex, NULL);
}

void hclgevf_update_link_status (struct hclgevf_dev *hdev, int link_state)
{
  vf_record (VF_EV_LINK, (u32) link_state, 0, NULL);
}

void hclgevf_reset_task_schedule (struct hclgevf_dev *hdev)
{
  vf_record (VF_EV_RESET_SCHED, 0, 0, NULL);
}

void hclgevf_mbx_task_schedule (struct hclgevf_dev *hdev)
{
  vf_record (VF_EV_MBX_SCHED, 0, 0, NULL);
}

void hclgevf_update_port_base_vlan_info (struct hclgevf_dev *hdev, u16 state,
                                         struct hclge_mbx_port_base_vlan *port_base_vlan)
{
  vf_record (VF_EV_VLAN, state, 0, port_base_vlan);
}

/* hns3_common's descriptor setup (hclge_comm_cmd.c), reduced to what the
** mailbox tests read back: a zeroed descriptor carrying the opcode.  The
** flag bits are not modelled. */
void hclge_comm_cmd_setup_basic_desc (struct hclge_desc *desc,
                                      enum hclge_opcode_type opcode, bool is_read)
{
  (void) is_read;
  memset (desc, 0, sizeof *desc);
  desc->opcode = (__le16) opcode;
}

/* The command queue: each test installs its own firmware model. */
static int (*vf_cmd_send_hook) (struct hclgevf_hw *hw, struct hclge_desc *desc, int num);
static int vf_cmd_sends;

int hclgevf_cmd_send (struct hclgevf_hw *hw, struct hclge_desc *desc, int num)
{
  vf_cmd_sends++;
  return vf_cmd_send_hook ? vf_cmd_send_hook (hw, desc, num) : 0;
}

/* ---- fixture ---- */
#define VF_BAR_SIZE 0x28000u           /* covers HCLGE_COMM_NIC_CRQ_{TAIL,HEAD}_REG */

struct vf_fixture {
  struct hclgevf_dev *hdev;
  struct pci_dev *pdev;
  u8 *bar;
  int desc_num;
};

static struct vf_fixture vf_fx;

static void vf_set_crq_tail (u32 tail)
{
  memcpy (vf_fx.bar + HCLGE_COMM_NIC_CRQ_TAIL_REG, &tail, sizeof tail);
}

static u32 vf_get_crq_head (void)
{
  u32 v;
  memcpy (&v, vf_fx.bar + HCLGE_COMM_NIC_CRQ_HEAD_REG, sizeof v);
  return v;
}

/* A fresh device with a CRQ of desc_num descriptors, next_to_use = ntu,
** the tail register equal to ntu (ring empty), an empty ARQ. */
static struct hclgevf_dev *vf_setup (hegel_testcase *tc, int desc_num, int ntu)
{
  vf_fx.hdev = hegel_alloc (tc, sizeof (struct hclgevf_dev));
  vf_fx.pdev = hegel_alloc (tc, sizeof (struct pci_dev));
  vf_fx.bar = hegel_alloc (tc, VF_BAR_SIZE);
  vf_fx.desc_num = desc_num;

  struct hclgevf_dev *hdev = vf_fx.hdev;
  hdev->pdev = vf_fx.pdev;
  hdev->hw.hw.io_base = vf_fx.bar;
  hdev->hw.hw.cmq.crq.desc = hegel_alloc (tc, sizeof (struct hclge_desc) * (size_t) desc_num);
  hdev->hw.hw.cmq.crq.desc_num = (u16) desc_num;
  hdev->hw.hw.cmq.crq.next_to_use = ntu;
  hdev->arq.hdev = hdev;
  vf_set_crq_tail ((u32) ntu);

  vf_nevents = 0;
  vf_cmd_sends = 0;
  vf_cmd_send_hook = NULL;
  shim_dev_msgs = 0;
  shim_usleeps = 0;
  shim_mutex_locks = 0;
  shim_setbit_watch = NULL;
  shim_setbit_watch_oob = 0;
  shim_setbit_watch_last_nr = -1;
  return hdev;
}

/* ---- PF -> VF message builders ---- */

/* The async codes hclgevf_mbx_handler queues to the ARQ. */
static const u16 vf_async_codes[] = {
  HCLGE_MBX_LINK_STAT_CHANGE, HCLGE_MBX_ASSERTING_RESET, HCLGE_MBX_LINK_STAT_MODE,
  HCLGE_MBX_PUSH_VLAN_INFO, HCLGE_MBX_PUSH_PROMISC_INFO,
};
#define VF_N_ASYNC_CODES ((int) (sizeof vf_async_codes / sizeof vf_async_codes[0]))

static int vf_is_async_code (u16 code)
{
  for (int i = 0; i < VF_N_ASYNC_CODES; i++)
    if (vf_async_codes[i] == code)
      return 1;
  return 0;
}

/* Draw a PF -> VF message.  kind: 0 = a response, 1 = one of the async
** codes, 2 = any 16-bit code.  The 14 payload bytes are arbitrary, except
** an ASSERTING_RESET carries a valid reset type unless wild_reset. */
static void vf_draw_pf_msg (hegel_testcase *tc, struct hclge_mbx_pf_to_vf_cmd *req,
                            int wild_reset)
{
  memset (req, 0, sizeof *req);
  int kind = hegel_draw_int (tc, 0, 2);
  u16 code;
  if (kind == 0)
    code = HCLGE_MBX_PF_VF_RESP;
  else if (kind == 1)
    code = vf_async_codes[hegel_draw_int (tc, 0, VF_N_ASYNC_CODES - 1)];
  else
    code = (u16) hegel_draw_int (tc, 0, 0xffff);
  req->msg.code = cpu_to_le16 (code);
  req->dest_vfid = (u8) hegel_draw_int (tc, 0, 255);
  req->match_id = cpu_to_le16 ((u16) hegel_draw_int (tc, 0, 0xffff));
  hegel_draw_bytes (tc, HCLGE_MBX_MAX_MSG_SIZE, HCLGE_MBX_MAX_MSG_SIZE,
                    req->msg.msg_data, HCLGE_MBX_MAX_MSG_SIZE);
  if (code == HCLGE_MBX_ASSERTING_RESET && !wild_reset) {
    u16 rt = (u16) hegel_draw_int (tc, 0, HNAE3_MAX_RESET - 1);
    memcpy (req->msg.msg_data, &rt, sizeof rt);         /* msg_q[1] */
  }
  if (code == HCLGE_MBX_PF_VF_RESP) {
    /* responses echo a VF opcode (u8) and subcode: keep them in range */
    req->msg.vf_mbx_msg_code = cpu_to_le16 ((u16) hegel_draw_int (tc, 0, 255));
    req->msg.vf_mbx_msg_subcode = cpu_to_le16 ((u16) hegel_draw_int (tc, 0, 255));
  }
}

/* Put a message in CRQ slot idx with the OUTVLD flag on or off. */
static void vf_put_crq (int idx, const struct hclge_mbx_pf_to_vf_cmd *req, int valid)
{
  struct hclge_desc *d = &vf_fx.hdev->hw.hw.cmq.crq.desc[idx];
  memset (d, 0, sizeof *d);
  memcpy (d->data, req, sizeof *req);
  d->flag = cpu_to_le16 (valid ? (1u << HCLGEVF_CMDQ_RX_OUTVLD_B) : 0);
}

/* A PF response to a synchronous VF request. */
static void vf_make_resp (struct hclge_mbx_pf_to_vf_cmd *r, u16 code, u16 subcode,
                          u16 status, u16 match_id, const u8 *data8)
{
  memset (r, 0, sizeof *r);
  r->msg.code = cpu_to_le16 (HCLGE_MBX_PF_VF_RESP);
  r->msg.vf_mbx_msg_code = cpu_to_le16 (code);
  r->msg.vf_mbx_msg_subcode = cpu_to_le16 (subcode);
  r->msg.resp_status = cpu_to_le16 (status);
  r->match_id = cpu_to_le16 (match_id);
  memcpy (r->msg.resp_data, data8, HCLGE_MBX_MAX_RESP_DATA_SIZE);
}

/* Firmware side: post n valid messages at the CRQ's next_to_use, move the
** tail register past them and raise the mailbox interrupt (run the
** handler), as the IRQ path does.  Needs n < desc_num. */
static void vf_deliver (const struct hclge_mbx_pf_to_vf_cmd *reqs, int n)
{
  struct hclge_comm_cmq_ring *crq = &vf_fx.hdev->hw.hw.cmq.crq;
  int slot = crq->next_to_use;
  for (int i = 0; i < n; i++) {
    vf_put_crq (slot, &reqs[i], 1);
    slot = (slot + 1) % vf_fx.desc_num;
  }
  vf_set_crq_tail ((u32) slot);
  hclgevf_mbx_handler (vf_fx.hdev);
}

static int vf_count_events (enum vf_ev_kind k)
{
  int n = 0;
  for (int i = 0; i < vf_nevents; i++)
    n += vf_events[i].kind == k;
  return n;
}

#endif /* HNS3VF_HARNESS_H */
