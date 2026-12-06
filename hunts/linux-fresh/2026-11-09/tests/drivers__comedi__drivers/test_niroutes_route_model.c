/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (differential, drivers/comedi/drivers/ni_routes.c): for any
** device table, any route-values family and any src, dest ints (table
** names, any NI name, register-like small values, boundaries, any int):
**   - ni_route_to_register(src, dest) equals a linear-search model of its
**     kernel-doc: -1 unless the device lists src for dest; else the direct
**     register value; for an RTSI (TRIGGER_LINE) dest without one, the
**     src->RGOUT0 value, else BIT(6) when some src->RTSI_BRD(i) exists; the
**     0x80 mark masked out, so a success is in [0, 0x7f];
**   - route_is_valid() is exactly (ni_route_to_register() >= 0);
**   - ni_lookup_route_register(src, dest) is -EINVAL outside the NI names
**     or for an unset cell, else the cell with the mark masked out;
**   - ni_is_cmd_dest and channel_is_pfi / _rtsi / _ctr match their lists
**     and ranges, also for negative and huge ints (the uapi constants are
**     unsigned, so a negative int compares as a huge one).
** No call may read out of bounds (ASan) or hit UB (UBSan). */
#include "niroutes_tu.h"

static int model_is_cmd_dest (int dest)
{
  return dest == (int) NI_AI_SampleClock || dest == (int) NI_AI_StartTrigger ||
         dest == (int) NI_AI_ConvertClock || dest == (int) NI_AO_SampleClock ||
         dest == (int) NI_AO_StartTrigger || dest == (int) NI_DI_SampleClock ||
         dest == (int) NI_DO_SampleClock;
}

static void test_route_model (hegel_testcase *tc)
{
  struct ni_route_tables t = nir_draw_tables (tc, NULL, NULL);
  int dest = nir_draw_signal (tc, t.valid_routes, 0, 0);
  int src = nir_draw_signal (tc, t.valid_routes, 1, dest);
  int got, want;
  s8 look;
  unsigned cell;
  char buf[96];

  snprintf (buf, sizeof buf, "src %d (0x%x), dest %d (0x%x)", src, (unsigned) src, dest,
            (unsigned) dest);
  hegel_note (tc, buf);

  got = ni_route_to_register (src, dest, &t);
  want = nir_model_route_to_register (src, dest, &t);
  HEGEL_ASSERT (got == want, "%s: ni_route_to_register(%d, %d) = %d, model %d",
                t.valid_routes->device, src, dest, got, want);
  HEGEL_ASSERT (got == -1 || (got >= 0 && got <= 0x7f),
                "ni_route_to_register(%d, %d) = %d: neither -1 nor a 7-bit value", src, dest,
                got);
  HEGEL_ASSERT (route_is_valid (src, dest, &t) == (got >= 0),
                "route_is_valid(%d, %d) disagrees with ni_route_to_register = %d", src, dest,
                got);

  look = ni_lookup_route_register (src, dest, &t);
  cell = nir_rv (t.route_values, src, dest);
  if (!cell)
    HEGEL_ASSERT (look == -EINVAL, "ni_lookup_route_register(%d, %d) = %d for an unset or "
                  "out-of-range cell, want -EINVAL", src, dest, (int) look);
  else
    HEGEL_ASSERT (look == (s8) (cell & 0x7f),
                  "ni_lookup_route_register(%d, %d) = %d, cell 0x%x", src, dest, (int) look,
                  cell);

  HEGEL_ASSERT ((int) ni_is_cmd_dest (dest) == model_is_cmd_dest (dest),
                "ni_is_cmd_dest(%d) = %d", dest, (int) ni_is_cmd_dest (dest));
  HEGEL_ASSERT ((int) channel_is_pfi (dest) == nir_model_is_pfi (dest),
                "channel_is_pfi(%d) = %d", dest, (int) channel_is_pfi (dest));
  HEGEL_ASSERT ((int) channel_is_rtsi (dest) == nir_model_is_rtsi (dest),
                "channel_is_rtsi(%d) = %d", dest, (int) channel_is_rtsi (dest));
  HEGEL_ASSERT ((int) channel_is_ctr (dest) == nir_model_is_ctr (dest),
                "channel_is_ctr(%d) = %d", dest, (int) channel_is_ctr (dest));
}

int main (void)
{
  nir_setup ();
  hegel_run_test_n (test_route_model, 2000);
  return 0;
}
