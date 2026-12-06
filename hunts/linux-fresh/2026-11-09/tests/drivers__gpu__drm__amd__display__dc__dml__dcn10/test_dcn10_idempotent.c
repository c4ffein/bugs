/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* dcn10_resource_construct_fp is idempotent: its result depends only on the
** context (version, revision, VRAM width), so running it a second time on
** its own output changes nothing (byte for byte), and raises no ASSERT the
** first run did not. */
#include "dcn10_harness.h"

static void test_idempotent (hegel_testcase *tc)
{
  struct dcn_case *c = hegel_alloc (tc, sizeof *c), *once = hegel_alloc (tc, sizeof *c);
  int asserts_first;

  memset (&dcn_w, 0, sizeof dcn_w);
  dcn_draw_case (tc, c, 0, 4096);
  dcn_note_case (tc, c);
  dcn_w.fp_depth = 1;
  dcn10_resource_construct_fp (&c->dc);
  asserts_first = dcn_w.asserts;
  memcpy (once, c, sizeof *c);
  once->dc.ctx = &once->ctx;          /* compare contents, not where they live */
  dcn10_resource_construct_fp (&c->dc);
  c->dc.ctx = &once->ctx;
  c->dc.dcn_soc = once->dc.dcn_soc;
  c->dc.dcn_ip = once->dc.dcn_ip;

  HEGEL_ASSERT (memcmp (&once->dc, &c->dc, sizeof c->dc) == 0, "second run changed struct dc");
  HEGEL_ASSERT (memcmp (&once->soc, &c->soc, sizeof c->soc) == 0,
                "second run changed the SoC bounding box (channels %d -> %d)",
                once->soc.number_of_channels, c->soc.number_of_channels);
  HEGEL_ASSERT (memcmp (&once->ip, &c->ip, sizeof c->ip) == 0, "second run changed dcn_ip");
  HEGEL_ASSERT (dcn_w.asserts == 2 * asserts_first, "second run raised %d asserts, first %d",
                dcn_w.asserts - asserts_first, asserts_first);
}

int main (void)
{
  hegel_run_test_n (test_idempotent, 1000);
  return 0;
}
