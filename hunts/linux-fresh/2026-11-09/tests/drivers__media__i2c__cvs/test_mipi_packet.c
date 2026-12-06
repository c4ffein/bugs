/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (round-trip / contract, cvs_config_mipi): for an arbitrary link
** configuration it builds a packet that, as actually written to the device,
**   - carries cmd_id unchanged, size == sizeof(conf), conf byte-identical;
**   - has crc == cvs_checksum(conf), so a receiver re-validating the payload
**     accepts it;
** and the ICVS_NO_MIPI_CONFIG quirk suppresses the write and returns 0
** without touching the bus. */
#include <stdlib.h>
#include "cvs_harness.h"

static void fill_conf (hegel_testcase *tc, struct icvs_link_cfg *conf)
{
  uint8_t *p = (uint8_t *) conf;
  uint8_t bytes[sizeof *conf];
  hegel_draw_bytes (tc, sizeof *conf, sizeof *conf, bytes, (int) sizeof *conf);
  memcpy (p, bytes, sizeof *conf);
}

static void test_mipi (hegel_testcase *tc)
{
  cvs_env e;
  struct icvs_cmd cmd;
  u16 raw_cmd_id;
  int no_mipi = hegel_draw_int (tc, 0, 1);
  int ret;

  cvs_env_init (&e);
  memset (&cmd, 0, sizeof cmd);
  raw_cmd_id = (u16) hegel_draw_int (tc, 0, 0xFFFF);
  cmd.cmd_id = cpu_to_be16 (raw_cmd_id);
  fill_conf (tc, &cmd.param.conf);
  if (no_mipi)
    e.ctx.quirks |= ICVS_NO_MIPI_CONFIG;

  ret = cvs_config_mipi (&e.ctx, &cmd, sizeof cmd);
  HEGEL_ASSERT (ret == 0, "cvs_config_mipi returned %d", ret);

  if (no_mipi) {
    HEGEL_ASSERT (e.model.send_len == 0, "NO_MIPI_CONFIG quirk still wrote %d bytes to the bus",
                  e.model.send_len);
    return;
  }

  /* the packet as written to the device */
  HEGEL_ASSERT (e.model.send_len == (int) sizeof (struct icvs_mipi_data_packet),
                "wrote %d bytes, packet is %zu", e.model.send_len,
                sizeof (struct icvs_mipi_data_packet));
  {
    struct icvs_mipi_data_packet pkt;
    u32 recomputed;
    memcpy (&pkt, e.model.send_buf, sizeof pkt);
    HEGEL_ASSERT (pkt.cmd_id == cmd.cmd_id, "packet cmd_id changed");
    HEGEL_ASSERT (pkt.size == sizeof (struct icvs_link_cfg),
                  "packet size %u, expected %zu", pkt.size, sizeof (struct icvs_link_cfg));
    HEGEL_ASSERT (memcmp (&pkt.conf, &cmd.param.conf, sizeof pkt.conf) == 0,
                  "packet conf differs from the command conf");
    recomputed = cvs_checksum (&pkt.conf, sizeof pkt.conf);
    HEGEL_ASSERT (pkt.crc == recomputed,
                  "packet crc 0x%x does not match checksum of its conf 0x%x", pkt.crc,
                  recomputed);
  }
}

int main (void)
{
  cvs_run (test_mipi, 1500);
  return 0;
}
