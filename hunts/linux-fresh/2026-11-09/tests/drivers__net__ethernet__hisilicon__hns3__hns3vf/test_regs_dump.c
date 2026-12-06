/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ethtool -d on a VF: the core allocates hclgevf_get_regs_len() bytes and
** hclgevf_get_regs() fills them (hns3vf/hclgevf_regs.c).
** Properties, for any queue count (0..1024) and used-vector count (1..65,
** the misc vector is always counted):
**   - get_regs writes inside the get_regs_len buffer (ASan, exact-size
**     malloc) and fills it completely (no trailing bytes left unwritten);
**   - the dump parses: header (magic "hns3regs", is_vf = 1), then TLVs
**     CMDQ, COMMON, RING x num_tqps, TQP_INTR x (num_msi_used - 1), each
**     len = 4 + 4 * its register count, lengths summing to the buffer;
**   - every value is the register at the address the TLV stands for
**     (fake BAR with a drawn pattern), and *version = fw_version. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hegel_c.h"

#include "hclgevf_regs.c"

static struct hclgevf_dev *g_hdev;

struct hclgevf_dev *hclgevf_ae_get_hdev (struct hnae3_handle *handle)
{
  (void) handle;
  return g_hdev;
}

static u32 pattern (u32 seed, size_t off)
{
  u32 x = (u32) off * 2654435761u ^ seed;
  x ^= x >> 15;
  x *= 0x2c1b3c6du;
  x ^= x >> 12;
  return x;
}

static u32 rd32 (const u8 *p)
{
  u32 v;
  memcpy (&v, p, 4);
  return v;
}

static void prop (hegel_testcase *tc)
{
  int num_tqps = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, 8) : hegel_draw_int (tc, 0, 1024);
  int num_msi_used = hegel_draw_int (tc, 1, 65);
  u32 seed = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  u32 fw = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  char buf[96];
  snprintf (buf, sizeof buf, "num_tqps=%d num_msi_used=%d", num_tqps, num_msi_used);
  hegel_note (tc, buf);

  /* BAR: common registers below 0x28000, ring j at 0x80000 + j * 0x200 */
  size_t bar_size = HCLGEVF_TQP_REG_OFFSET + (size_t) (num_tqps + 1) * HCLGEVF_TQP_REG_SIZE;
  u8 *bar = hegel_alloc (tc, bar_size);
  for (size_t o = 0; o + 4 <= bar_size; o += 4) {
    u32 v = pattern (seed, o);
    memcpy (bar + o, &v, 4);
  }

  struct hclgevf_dev *hdev = hegel_alloc (tc, sizeof *hdev);
  g_hdev = hdev;
  hdev->hw.hw.io_base = bar;
  hdev->num_tqps = (u16) num_tqps;
  hdev->num_msi_used = (u16) num_msi_used;
  hdev->fw_version = fw;
  hdev->htqp = hegel_alloc (tc, sizeof (struct hclge_comm_tqp) * (size_t) (num_tqps + 1));
  for (int j = 0; j < num_tqps; j++)
    hdev->htqp[j].q.io_base = bar + HCLGEVF_TQP_REG_OFFSET + (size_t) j * HCLGEVF_TQP_REG_SIZE;

  int len = hclgevf_get_regs_len (&hdev->nic);
  HEGEL_ASSERT (len > 0 && len % 4 == 0, "regs_len %d", len);
  u8 *data = malloc ((size_t) len);            /* exact size, as ethtool does */
  HEGEL_ASSERT (data != NULL, "malloc(%d)", len);
  memset (data, 0xee, (size_t) len);
  u32 version = 0;
  hclgevf_get_regs (&hdev->nic, &version, data);

  HEGEL_ASSERT (version == fw, "version %#x, fw_version %#x", version, fw);
  struct hclgevf_reg_header hdr;
  memcpy (&hdr, data, sizeof hdr);
  HEGEL_ASSERT (hdr.magic_number == HCLGEVF_REG_MAGIC_NUMBER, "bad magic %#llx",
                (unsigned long long) hdr.magic_number);
  HEGEL_ASSERT (hdr.is_vf == 1, "is_vf %u", hdr.is_vf);

  size_t pos = sizeof hdr;
  int ntlv = 0;
  int want_tlvs = 2 + num_tqps + (num_msi_used - 1);
  while (pos < (size_t) len) {
    HEGEL_ASSERT (pos + 4 <= (size_t) len, "TLV header cut at %zu of %d", pos, len);
    struct hclgevf_reg_tlv t;
    memcpy (&t, data + pos, sizeof t);
    int want_tag, idx;
    const u32 *list;
    size_t nregs;
    if (ntlv == 0) {
      want_tag = HCLGEVF_REG_TAG_CMDQ; list = cmdq_reg_addr_list;
      nregs = ARRAY_SIZE (cmdq_reg_addr_list); idx = 0;
    } else if (ntlv == 1) {
      want_tag = HCLGEVF_REG_TAG_COMMON; list = common_reg_addr_list;
      nregs = ARRAY_SIZE (common_reg_addr_list); idx = 0;
    } else if (ntlv < 2 + num_tqps) {
      want_tag = HCLGEVF_REG_TAG_RING; list = ring_reg_addr_list;
      nregs = ARRAY_SIZE (ring_reg_addr_list); idx = ntlv - 2;
    } else {
      want_tag = HCLGEVF_REG_TAG_TQP_INTR; list = tqp_intr_reg_addr_list;
      nregs = ARRAY_SIZE (tqp_intr_reg_addr_list); idx = ntlv - 2 - num_tqps;
    }
    HEGEL_ASSERT (ntlv < want_tlvs, "more TLVs than %d", want_tlvs);
    HEGEL_ASSERT (t.tag == want_tag, "TLV %d tag %u, expected %d", ntlv, t.tag, want_tag);
    HEGEL_ASSERT (t.len == 4 + 4 * nregs, "TLV %d len %u, expected %zu", ntlv, t.len, 4 + 4 * nregs);
    HEGEL_ASSERT (pos + t.len <= (size_t) len, "TLV %d runs past the buffer", ntlv);
    for (size_t i = 0; i < nregs; i++) {
      size_t off;
      if (want_tag == HCLGEVF_REG_TAG_RING)
        off = (size_t) idx * HCLGEVF_TQP_REG_SIZE + list[i];
      else if (want_tag == HCLGEVF_REG_TAG_TQP_INTR)
        off = list[i] + 4u * (size_t) idx;
      else
        off = list[i];
      u32 got = rd32 (data + pos + 4 + 4 * i);
      HEGEL_ASSERT (off + 4 <= bar_size, "register offset %#zx outside the fake BAR", off);
      HEGEL_ASSERT (got == rd32 (bar + off), "TLV %d reg %zu (%#zx): %#x, register holds %#x",
                    ntlv, i, off, got, rd32 (bar + off));
    }
    pos += t.len;
    ntlv++;
  }
  HEGEL_ASSERT (ntlv == want_tlvs, "%d TLVs, expected %d", ntlv, want_tlvs);
  HEGEL_ASSERT (pos == (size_t) len, "TLVs cover %zu of %d bytes", pos, len);
  free (data);
}

int main (void)
{
  hegel_run_test_n (prop, 300);
  return 0;
}
