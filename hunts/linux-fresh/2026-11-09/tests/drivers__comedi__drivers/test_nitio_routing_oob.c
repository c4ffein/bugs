/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_get_routing / ni_tio_set_routing /
** ni_tio_unset_routing, robustness): the counter number encoded in a
** device-global destination name (NI_CtrGate(i), NI_CtrAux(i), NI_CtrA/B/Z(i),
** i in 0..NI_MAX_COUNTERS-1 = 0..7) may name a counter the device does not
** have (e/m series: 2 counters; one-chip 660x: 4).  Such a destination
** must be refused with -EINVAL without touching memory outside
** counter_dev->counters[] and without any register write.
**
** Reading ni_tio_get_routing: `ctr_index = (dest - NI_COUNTER_NAMES_BASE) %
** NI_MAX_COUNTERS` indexes counters[] without comparing against
** num_counters.  Whether a caller can pass such a dest depends on the
** board's routing tables (ni_route_to_register is checked first in
** ni_mio_common.c); this checks the exported function's own contract.
** Expected red (ASan heap-buffer-overflow, or a garbage counter). */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static void test_routing_oob (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  unsigned int idx;
  int kind, op;
  unsigned int dest;
  char buf[160];
  int ret;

  hegel_assume (tc, d->num_counters < NI_MAX_COUNTERS);
  idx = (unsigned int)hegel_draw_int (tc, (int)d->num_counters, NI_MAX_COUNTERS - 1);
  kind = hegel_draw_int (tc, 0, 4);
  op = hegel_draw_int (tc, 0, 2);
  switch (kind) {
  case 0:  dest = NI_CtrGate (idx); break;
  case 1:  dest = NI_CtrAux (idx); break;
  case 2:  dest = NI_CtrA (idx); break;
  case 3:  dest = NI_CtrB (idx); break;
  default: dest = NI_CtrZ (idx); break;
  }
  snprintf (buf, sizeof buf, "num_counters %u, dest 0x%x names counter %u, op %d",
            d->num_counters, dest, idx, op);
  hegel_note (tc, buf);

  nf.nlog = 0;
  if (op == 0)
    ret = ni_tio_get_routing (d, dest);
  else if (op == 1)
    ret = ni_tio_set_routing (d, dest, 1);
  else
    ret = ni_tio_unset_routing (d, dest);
  HEGEL_ASSERT (ret == -EINVAL, "dest 0x%x for missing counter %u returned %d, expected -EINVAL",
                dest, idx, ret);
  HEGEL_ASSERT (nf.nlog == 0 && nf.bad_access == 0,
                "dest 0x%x for missing counter %u wrote %u registers", dest, idx, nf.nlog);
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_routing_oob, 500);
  return 0;
}
