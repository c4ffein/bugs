/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* dcn10_resource_construct_fp writes only what it is about: from any
** starting state (all bytes drawn), every byte of struct dc, its context,
** SoC bounding box and IP parameters is unchanged except
**   dml.ip.max_num_dpp, debug.disable_dmcu,
**   dcn_soc->{dram_clock_change_latency, urgent_latency, number_of_channels,
**             fabric_and_dram_bandwidth_v*},
**   dcn_ip->max_num_dpp;
** the context (version, revision, VRAM width) is read-only. */
#include "dcn10_harness.h"

#define FIELD(s, f) offsetof (s, f), sizeof (((s *) 0)->f)

struct span { size_t off, len; };

static int allowed (const struct span *sp, int n, size_t i)
{
  int k;
  for (k = 0; k < n; k++)
    if (i >= sp[k].off && i < sp[k].off + sp[k].len)
      return 1;
  return 0;
}

static void compare (hegel_testcase *tc, const char *what, const void *a, const void *b,
                     size_t len, const struct span *sp, int n)
{
  const unsigned char *x = a, *y = b;
  size_t i;
  for (i = 0; i < len; i++)
    if (x[i] != y[i])
      HEGEL_ASSERT (allowed (sp, n, i), "%s: byte %zu (outside every written field) changed "
                    "%#x -> %#x", what, i, x[i], y[i]);
  (void) tc;
}

static void test_frame (hegel_testcase *tc)
{
  struct dcn_case *c = hegel_alloc (tc, sizeof *c), *before = hegel_alloc (tc, sizeof *c);
  const struct span dc_ok[] = {
    { FIELD (struct dc, dml.ip.max_num_dpp) }, { FIELD (struct dc, debug.disable_dmcu) },
  };
  const struct span soc_ok[] = {
    { FIELD (struct dcn_soc_bounding_box, dram_clock_change_latency) },
    { FIELD (struct dcn_soc_bounding_box, urgent_latency) },
    { FIELD (struct dcn_soc_bounding_box, number_of_channels) },
    { FIELD (struct dcn_soc_bounding_box, fabric_and_dram_bandwidth_vmax0p9) },
    { FIELD (struct dcn_soc_bounding_box, fabric_and_dram_bandwidth_vnom0p8) },
    { FIELD (struct dcn_soc_bounding_box, fabric_and_dram_bandwidth_vmid0p72) },
    { FIELD (struct dcn_soc_bounding_box, fabric_and_dram_bandwidth_vmin0p65) },
  };
  const struct span ip_ok[] = { { FIELD (struct dcn_ip_params, max_num_dpp) } };

  memset (&dcn_w, 0, sizeof dcn_w);
  dcn_draw_case (tc, c, 0, 4096);
  dcn_note_case (tc, c);
  memcpy (before, c, sizeof *c);
  dcn_w.fp_depth = 1;
  dcn10_resource_construct_fp (&c->dc);

  HEGEL_ASSERT (c->dc.ctx == &c->ctx && c->dc.dcn_soc == &c->soc && c->dc.dcn_ip == &c->ip,
                "struct dc pointers changed");
  compare (tc, "struct dc", &before->dc, &c->dc, sizeof c->dc, dc_ok, 2);
  compare (tc, "dc_context", &before->ctx, &c->ctx, sizeof c->ctx, NULL, 0);
  compare (tc, "dcn_soc_bounding_box", &before->soc, &c->soc, sizeof c->soc, soc_ok, 7);
  compare (tc, "dcn_ip_params", &before->ip, &c->ip, sizeof c->ip, ip_ok, 1);
}

int main (void)
{
  hegel_run_test_n (test_frame, 1000);
  return 0;
}
