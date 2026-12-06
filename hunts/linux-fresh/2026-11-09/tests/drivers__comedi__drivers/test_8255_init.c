/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* subdev_8255_io_init / _mm_init / _cb_init and subdev_8255_regbase
** (drivers/comedi/drivers/comedi_8255.c): the kernel-doc contract.
**
** Properties, for a chip reached by port I/O (iobase + regbase), MMIO
** (mmio + regbase) or a driver callback (context), with the private-data
** allocation failing on drawn cases:
**  - allocation failure: -ENOMEM and no bus access;
**  - cb_init with a NULL callback: -EINVAL, nothing allocated, no access;
**  - success: 0; a DIO subdevice of 24 channels, maxdata 1, readable and
**    writable, insn_bits and insn_config set; subdev_8255_regbase returns
**    the regbase (or the callback context);
**  - exactly one bus access: the control register gets a mode-0 control
**    word with all four port groups as inputs (io_bits is 0), and every
**    access hits the chip's 4 registers (model). */
#include "t8255_common.h"

static void test_8255_init (hegel_testcase * tc)
{
  struct t8255 t;
  int fail = hegel_draw_int (tc, 0, 1);
  int null_cb = hegel_draw_int (tc, 0, 3) == 0;

  if (null_cb) {
    memset (&t, 0, sizeof t);
    shim_alloc_calls = 0;
    int r = subdev_8255_cb_init (&t.dev, &t.s, NULL, 0x500);
    HEGEL_ASSERT (r == -EINVAL, "NULL callback: returned %d", r);
    HEGEL_ASSERT (shim_alloc_calls == 0 && t.s.private == NULL, "NULL callback: allocated");
    return;
  }
  shim_alloc_fail_at = fail ? 1 : 0;
  int r = t8255_draw (tc, &t, 0);
  shim_alloc_fail_at = 0;
  if (fail) {
    HEGEL_ASSERT (r == -ENOMEM, "allocation failure: returned %d", r);
    HEGEL_ASSERT (shim_bus_accesses == 0, "allocation failure: touched the bus");
    return;
  }
  HEGEL_ASSERT (r == 0, "init returned %d", r);
  HEGEL_ASSERT (!P.bad, "%s", P.bad_msg);
  HEGEL_ASSERT (t.s.type == COMEDI_SUBD_DIO && t.s.n_chan == 24 && t.s.maxdata == 1
                && (t.s.subdev_flags & SDF_READABLE) && (t.s.subdev_flags & SDF_WRITABLE)
                && t.s.insn_bits && t.s.insn_config && t.s.range_table,
                "subdevice fields not set");
  unsigned long rb = subdev_8255_regbase (&t.s);
  unsigned long want = t.kind == T8255_CB ? (unsigned long) t.chip : t.regbase;
  HEGEL_ASSERT (rb == want, "regbase 0x%lx, expected 0x%lx", rb, want);
  HEGEL_ASSERT (shim_bus_accesses == 1 && P.nctrl == 1, "init: %lu accesses, %u control words",
                shim_bus_accesses, P.nctrl);
  HEGEL_ASSERT (P.ctrl == 0x9b, "init control word 0x%02x, expected 0x9b (mode 0, all in)",
                P.ctrl);
  HEGEL_ASSERT (t.kind != T8255_CB || t8255_cb_calls == 1, "callback called %d times",
                t8255_cb_calls);
  free (t.s.private);
}

int main (void)
{
  hegel_run_test_n (test_8255_init, 500);
  return 0;
}
