/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for dc/dml/dcn10/dcn10_fpu.c: the fake world (shim/dcn10_world.h),
** the file itself (DCN10_FPU_C, from the checkout), and a generator for the
** inputs of dcn10_resource_construct_fp: a struct dc whose context, SoC
** bounding box, IP parameters and DML copy are filled with drawn bytes,
** then given a drawn DCE version, internal revision and VRAM width. */
#ifndef DCN10_HARNESS_H
#define DCN10_HARNESS_H

#include "hegel_c.h"
#include "dcn10_world.h"
#include DCN10_FPU_C

struct dcn_case {
  struct dc dc;
  struct dc_context ctx;
  struct dcn_soc_bounding_box soc;
  struct dcn_ip_params ip;
};

/* Revisions: around the Raven 1 / Raven 2 / F0 boundaries, or anything. */
static uint32_t dcn_draw_rev (hegel_testcase *tc)
{
  static const uint32_t edges[] = { 0x00, 0x01, 0x21, 0x41, 0x81, 0xEF, 0xF0, 0xF1, 0xFE, 0xFF,
                                    0x100 };
  if (hegel_draw_int (tc, 0, 2) == 0)
    return (uint32_t) hegel_draw_i64 (tc, 0, UINT32_MAX);
  return edges[hegel_draw_int (tc, 0, (int) (sizeof edges / sizeof edges[0]) - 1)];
}

static void dcn_draw_case (hegel_testcase *tc, struct dcn_case *c, uint32_t vram_lo,
                           uint32_t vram_hi)
{
  static const enum dce_version versions[] = { DCN_VERSION_1_0, DCN_VERSION_1_01,
                                               DCN_VERSION_2_0, DCE_VERSION_UNKNOWN };
  hegel_draw_bytes (tc, (int) sizeof c->dc, (int) sizeof c->dc, (uint8_t *) &c->dc,
                    (int) sizeof c->dc);
  hegel_draw_bytes (tc, (int) sizeof c->ctx, (int) sizeof c->ctx, (uint8_t *) &c->ctx,
                    (int) sizeof c->ctx);
  hegel_draw_bytes (tc, (int) sizeof c->soc, (int) sizeof c->soc, (uint8_t *) &c->soc,
                    (int) sizeof c->soc);
  hegel_draw_bytes (tc, (int) sizeof c->ip, (int) sizeof c->ip, (uint8_t *) &c->ip,
                    (int) sizeof c->ip);
  c->dc.ctx = &c->ctx;
  c->dc.dcn_soc = &c->soc;
  c->dc.dcn_ip = &c->ip;
  c->ctx.dce_version = versions[hegel_draw_int (tc, 0, 3)];
  c->ctx.asic_id.hw_internal_rev = dcn_draw_rev (tc);
  c->ctx.asic_id.vram_width = (uint32_t) hegel_draw_i64 (tc, vram_lo, vram_hi);
}

static void dcn_note_case (hegel_testcase *tc, const struct dcn_case *c)
{
  char buf[160];
  snprintf (buf, sizeof buf, "dce_version %d, hw_internal_rev %#x, vram_width %u",
            (int) c->ctx.dce_version, c->ctx.asic_id.hw_internal_rev, c->ctx.asic_id.vram_width);
  hegel_note (tc, buf);
}

#endif /* DCN10_HARNESS_H */
