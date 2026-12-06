/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* risp_conf_dma_prepare() (core-io.c) appends one (address, value) pair per
** RPP register write to the VSP-X ConfigDMA buffer.  The buffer is
** RISP_IO_PARAMS_BUF_SIZE bytes, allocated by vsp1_isp_alloc_buffer(), and
** risp_io_params_buffer_prepare() starts the pairs after an 8-byte header
** (cpu_addr + 2 words).
**
** Property: however many writes the RPP issues, every pair the callback
** accepts lies inside the allocation (ASan sees the exact-size malloc), the
** accepted pairs are stored as (base | offset, value) in order, and once it
** refuses (-ENOMEM) it keeps refusing without writing. */
#include "risp_harness.h"

static void test_conf_dma_bounds (hegel_testcase *tc)
{
  fx_reset_globals ();
  /* Writes to attempt: biased toward the capacity boundary. */
  unsigned int n;
  if (HEGEL_DRAW_BOOL ())
    n = (unsigned int) HEGEL_DRAW_INT (2040, 2056);
  else
    n = (unsigned int) HEGEL_DRAW_INT (0, 2100);
  u32 base = HEGEL_DRAW_BOOL () ? 0xfe400000u : (u32) HEGEL_DRAW_INT (0, 0x7fff) << 16;

  struct vsp1_isp_buffer_desc b;
  memset (&b, 0, sizeof (b));
  if (vsp1_isp_alloc_buffer (&fx_vspx_dev, RISP_IO_PARAMS_BUF_SIZE, &b))
    hegel_fail ("alloc");
  memset (b.cpu_addr, 0, RISP_IO_PARAMS_BUF_SIZE);
  u32 *cpu = b.cpu_addr;

  struct risp_conf_dma_write_desc desc = { .buf = cpu + 2, .base = base, .count = 0 };
  char note[96];
  snprintf (note, sizeof (note), "writes attempted=%u base=0x%08x", n, base);
  hegel_note (tc, note);

  unsigned int accepted = 0;
  int refused = 0;
  for (unsigned int i = 0; i < n; i++) {
    u32 off = (i * 4u) & 0xfffcu;
    int ret = risp_conf_dma_prepare (&desc, off, 0x5a000000u | i);
    if (ret == 0) {
      HEGEL_ASSERT (!refused, "write %u accepted after an earlier -ENOMEM", i);
      accepted++;
      /* The pair just written must lie inside the buffer. */
      size_t end_byte = 8u + (size_t) accepted * 8u;
      HEGEL_ASSERT (end_byte <= RISP_IO_PARAMS_BUF_SIZE,
                    "pair %u ends at byte %zu, past the %d-byte ConfigDMA buffer",
                    accepted, end_byte, RISP_IO_PARAMS_BUF_SIZE);
    } else {
      HEGEL_ASSERT (ret == -ENOMEM, "unexpected error %d", ret);
      refused = 1;
    }
  }
  HEGEL_ASSERT (desc.count == accepted, "count %u != accepted %u", desc.count, accepted);
  for (unsigned int i = 0; i < accepted; i++) {
    HEGEL_ASSERT (cpu[2 + 2 * i] == (base | ((i * 4u) & 0xfffcu)), "pair %u address wrong", i);
    HEGEL_ASSERT (cpu[3 + 2 * i] == (0x5a000000u | i), "pair %u value wrong", i);
  }
  /* The capacity it accepts must be reachable without overflow:
  ** (16384 - 8) / 8 = 2047 pairs. */
  HEGEL_ASSERT (accepted <= (RISP_IO_PARAMS_BUF_SIZE - 8) / 8,
                "accepted %u pairs, buffer holds %d after the header", accepted,
                (RISP_IO_PARAMS_BUF_SIZE - 8) / 8);
  vsp1_isp_free_buffer (&fx_vspx_dev, &b);
}

int main (void)
{
  hegel_run_test_n (test_conf_dma_bounds, 500);
  return 0;
}
