/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for the dcn20_opp.c tests.
**
** dcn20_opp.c is #included straight from the kernel checkout (never copied).
** Its kernel includes resolve as follows (see the Makefile's -I order):
**   core_types.h, dm_services.h  -> shim/ (minimal stand-ins)
**   dcn10/dcn10_opp.h            -> the real kernel header (dc/opp/)
**     opp.h                      -> shim/opp.h (types + enums, kernel values)
**   reg_helper.h                 -> the real kernel header (dc/inc/)
** Register masks/shifts come from the real asic_reg dcn_2_0_0_sh_mask.h,
** through the driver's own OPP_MASK_SH_LIST_DCN20 macro, exactly as
** dcn20_resource.c builds them.  Register addresses come from the driver's
** own OPP_REG_LIST_DCN20 / OPP_REG_LIST_DCN30 macros, with SRI() giving each
** listed register a distinct fake address; a register the list omits keeps
** address 0, as it does in the real driver.
**
** The register file is an array; the generic_reg_* entry points (dc_helper.c
** in the kernel, which drags in all of dc.h) are re-implemented here from
** their documented semantics (set fields under mask), and additionally record
** contract violations: an access to address 0, a zero mask (the kernel
** ASSERTs mask != 0), and a field value that does not fit its field. */
#ifndef OPP_HARNESS_H
#define OPP_HARNESS_H

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "hegel_c.h"

#include "dcn20_opp.c"
#include "dcn30/dcn30_opp.h"
#include "dcn/dcn_2_0_0_sh_mask.h"

/* ---- fake register file ---------------------------------------------- */

#define FAKE_NREG 64

static uint32_t fake_mmio[FAKE_NREG];
static unsigned fake_writes[FAKE_NREG];
static int fake_addr0_count;
static const char *fake_addr0_func;
static int fake_zero_mask_count;
static int fake_overflow_count;
static uint32_t fake_overflow_addr, fake_overflow_val, fake_overflow_mask;
static int fake_assert_count;
static const char *fake_assert_expr;
static int fake_oob_count;

void shim_dc_assert_failed (const char *expr, const char *file, int line)
{
  (void) file; (void) line;
  fake_assert_count++;
  fake_assert_expr = expr;
}

uint32_t dm_read_reg_func (const struct dc_context *ctx, uint32_t address,
                           const char *func_name)
{
  (void) ctx;
  if (address == 0) {
    fake_addr0_count++;
    fake_addr0_func = func_name;
  }
  if (address >= FAKE_NREG) {
    fake_oob_count++;
    return 0;
  }
  return fake_mmio[address];
}

void dm_write_reg_func (const struct dc_context *ctx, uint32_t address,
                        uint32_t value, const char *func_name)
{
  (void) ctx;
  if (address == 0) {
    fake_addr0_count++;
    fake_addr0_func = func_name;
  }
  if (address >= FAKE_NREG) {
    fake_oob_count++;
    return;
  }
  fake_mmio[address] = value;
  fake_writes[address]++;
}

static void fake_field (uint32_t addr, uint32_t *val, uint32_t *msk,
                        uint32_t shift, uint32_t mask, uint32_t fv)
{
  if (mask == 0)
    fake_zero_mask_count++;
  if (shift < 32 && (((uint64_t) fv << shift) & ~(uint64_t) mask) != 0) {
    fake_overflow_count++;
    fake_overflow_addr = addr;
    fake_overflow_val = fv;
    fake_overflow_mask = mask;
  }
  *val = (*val & ~mask) | (mask & (shift < 32 ? (uint32_t) (fv << shift) : 0));
  *msk |= mask;
}

static void fake_fields (uint32_t addr, uint32_t *val, uint32_t *msk, int n,
                         uint32_t shift1, uint32_t mask1, uint32_t fv1, va_list ap)
{
  fake_field (addr, val, msk, shift1, mask1, fv1);
  for (int i = 1; i < n; i++) {
    uint32_t s = va_arg (ap, uint32_t);
    uint32_t m = va_arg (ap, uint32_t);
    uint32_t v = va_arg (ap, uint32_t);
    fake_field (addr, val, msk, s & 0xff, m, v);
  }
}

uint32_t generic_reg_set_ex (const struct dc_context *ctx,
                             uint32_t addr, uint32_t reg_val, int n,
                             uint8_t shift1, uint32_t mask1, uint32_t field_value1, ...)
{
  uint32_t val = 0, msk = 0;
  va_list ap;
  va_start (ap, field_value1);
  fake_fields (addr, &val, &msk, n, shift1, mask1, field_value1, ap);
  va_end (ap);
  reg_val = (reg_val & ~msk) | val;
  dm_write_reg_func (ctx, addr, reg_val, "generic_reg_set_ex");
  return reg_val;
}

uint32_t generic_reg_update_ex (const struct dc_context *ctx,
                                uint32_t addr, int n,
                                uint8_t shift1, uint32_t mask1, uint32_t field_value1, ...)
{
  uint32_t val = 0, msk = 0, reg_val;
  va_list ap;
  va_start (ap, field_value1);
  fake_fields (addr, &val, &msk, n, shift1, mask1, field_value1, ap);
  va_end (ap);
  reg_val = dm_read_reg_func (ctx, addr, "generic_reg_update_ex");
  reg_val = (reg_val & ~msk) | val;
  dm_write_reg_func (ctx, addr, reg_val, "generic_reg_update_ex");
  return reg_val;
}

uint32_t generic_reg_get (const struct dc_context *ctx, uint32_t addr,
                          uint8_t shift, uint32_t mask, uint32_t *field_value)
{
  uint32_t reg_val = dm_read_reg_func (ctx, addr, "generic_reg_get");
  if (mask == 0)
    fake_zero_mask_count++;
  *field_value = (mask & reg_val) >> shift;
  return reg_val;
}

uint32_t generic_reg_get2 (const struct dc_context *ctx, uint32_t addr,
                           uint8_t shift1, uint32_t mask1, uint32_t *field_value1,
                           uint8_t shift2, uint32_t mask2, uint32_t *field_value2)
{
  uint32_t reg_val = dm_read_reg_func (ctx, addr, "generic_reg_get2");
  if (mask1 == 0 || mask2 == 0)
    fake_zero_mask_count++;
  *field_value1 = (mask1 & reg_val) >> shift1;
  *field_value2 = (mask2 & reg_val) >> shift2;
  return reg_val;
}

/* ---- dcn10 functions dcn20_opp_funcs points at (not under test) -------- */

static int opp1_stub_calls;

void opp1_set_dyn_expansion (struct output_pixel_processor *opp,
                             enum dc_color_space color_sp,
                             enum dc_color_depth color_dpth,
                             enum signal_type signal)
{ (void) opp; (void) color_sp; (void) color_dpth; (void) signal; opp1_stub_calls++; }

void opp1_program_fmt (struct output_pixel_processor *opp,
                       struct bit_depth_reduction_params *fmt_bit_depth,
                       struct clamping_and_pixel_encoding_params *clamping)
{ (void) opp; (void) fmt_bit_depth; (void) clamping; opp1_stub_calls++; }

void opp1_program_bit_depth_reduction (struct output_pixel_processor *opp,
                                       const struct bit_depth_reduction_params *params)
{ (void) opp; (void) params; opp1_stub_calls++; }

void opp1_program_stereo (struct output_pixel_processor *opp, bool enable,
                          const struct dc_crtc_timing *timing)
{ (void) opp; (void) enable; (void) timing; opp1_stub_calls++; }

void opp1_pipe_clock_control (struct output_pixel_processor *opp, bool enable)
{ (void) opp; (void) enable; opp1_stub_calls++; }

void opp1_destroy (struct output_pixel_processor **opp)
{ (void) opp; opp1_stub_calls++; }

/* ---- register lists, masks and shifts, as the resource files build them - */

enum { H_SRI_BASE = __COUNTER__ };
#define SRI(reg_name, block, id) .reg_name = (uint32_t) (__COUNTER__ - H_SRI_BASE)

/* DCN 2.0 (dcn20_resource.c, dcn21_resource.c) */
static const struct dcn20_opp_registers h_regs_dcn20 = { OPP_REG_LIST_DCN20 (0) };
/* DCN 3.0 / 3.01 / 3.03 / 3.1x (dcn30_resource.c, dcn314_resource.c, ...),
** which also construct the opp with dcn20_opp_construct() */
static const struct dcn20_opp_registers h_regs_dcn30 = { OPP_REG_LIST_DCN30 (0) };

static const struct dcn20_opp_shift h_shift = { OPP_MASK_SH_LIST_DCN20 (__SHIFT) };
static const struct dcn20_opp_mask h_mask = { OPP_MASK_SH_LIST_DCN20 (_MASK) };

static struct dc h_dc;
static struct dc_context h_ctx;
static struct dcn20_opp h_opp;

#define H_NREGS ((int) (sizeof (struct dcn20_opp_registers) / sizeof (uint32_t)))

/* Reset everything and construct the opp over the given register list. */
static struct output_pixel_processor *h_setup (const struct dcn20_opp_registers *regs)
{
  memset (fake_mmio, 0, sizeof fake_mmio);
  memset (fake_writes, 0, sizeof fake_writes);
  fake_addr0_count = 0;
  fake_addr0_func = NULL;
  fake_zero_mask_count = 0;
  fake_overflow_count = 0;
  fake_assert_count = 0;
  fake_assert_expr = NULL;
  fake_oob_count = 0;
  opp1_stub_calls = 0;
  memset (&h_dc, 0, sizeof h_dc);
  memset (&h_ctx, 0, sizeof h_ctx);
  memset (&h_opp, 0, sizeof h_opp);
  h_ctx.dc = &h_dc;
  dcn20_opp_construct (&h_opp, &h_ctx, 0, regs, &h_shift, &h_mask);
  return &h_opp.base;
}

/* Fill every listed register with drawn contents (stale hardware state). */
static void h_draw_regfile (hegel_testcase *tc)
{
  for (int a = 1; a < FAKE_NREG; a++)
    fake_mmio[a] = 0;
  for (int i = 0; i < H_NREGS; i++) {
    uint32_t a = ((const uint32_t *) h_opp.regs)[i];
    if (a != 0 && a < FAKE_NREG)
      fake_mmio[a] = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
  }
  memset (fake_writes, 0, sizeof fake_writes);
}

/* Field access on the fake register file. */
#define H_ADDR(reg) (h_opp.regs->reg)
#define H_GET(reg, field) \
  ((fake_mmio[H_ADDR (reg)] & h_mask.field) >> h_shift.field)
#define H_PUT(reg, field, v) \
  (fake_mmio[H_ADDR (reg)] = (fake_mmio[H_ADDR (reg)] & ~h_mask.field) | \
                             (h_mask.field & ((uint32_t) (v) << h_shift.field)))

/* The harness-level contract every call must satisfy. */
#define H_ASSERT_CLEAN(what) \
  do { \
    HEGEL_ASSERT (fake_addr0_count == 0, "%s: %d access(es) to register address 0 " \
                  "(register missing from the list), last from %s", what, \
                  fake_addr0_count, fake_addr0_func ? fake_addr0_func : "?"); \
    HEGEL_ASSERT (fake_zero_mask_count == 0, "%s: field with zero mask used (%d)", \
                  what, fake_zero_mask_count); \
    HEGEL_ASSERT (fake_assert_count == 0, "%s: DC ASSERT(%s) fired", what, \
                  fake_assert_expr ? fake_assert_expr : "?"); \
    HEGEL_ASSERT (fake_oob_count == 0, "%s: fake address out of range", what); \
  } while (0)

#define H_ASSERT_NO_OVERFLOW(what) \
  HEGEL_ASSERT (fake_overflow_count == 0, "%s: value 0x%x does not fit field mask 0x%x " \
                "of register @%u (truncated)", what, fake_overflow_val, \
                fake_overflow_mask, fake_overflow_addr)

static const enum controller_dp_test_pattern h_patterns[] = {
  CONTROLLER_DP_TEST_PATTERN_D102,
  CONTROLLER_DP_TEST_PATTERN_SYMBOLERROR,
  CONTROLLER_DP_TEST_PATTERN_PRBS7,
  CONTROLLER_DP_TEST_PATTERN_COLORSQUARES,
  CONTROLLER_DP_TEST_PATTERN_VERTICALBARS,
  CONTROLLER_DP_TEST_PATTERN_HORIZONTALBARS,
  CONTROLLER_DP_TEST_PATTERN_COLORRAMP,
  CONTROLLER_DP_TEST_PATTERN_VIDEOMODE,
  CONTROLLER_DP_TEST_PATTERN_RESERVED_8,
  CONTROLLER_DP_TEST_PATTERN_RESERVED_9,
  CONTROLLER_DP_TEST_PATTERN_RESERVED_A,
  CONTROLLER_DP_TEST_PATTERN_COLORSQUARES_CEA,
  CONTROLLER_DP_TEST_PATTERN_SOLID_COLOR,
};
#define H_NPATTERNS ((int) (sizeof h_patterns / sizeof h_patterns[0]))

static enum controller_dp_test_pattern h_draw_pattern (hegel_testcase *tc)
{
  return h_patterns[hegel_draw_int (tc, 0, H_NPATTERNS - 1)];
}

static enum dc_color_depth h_draw_depth (hegel_testcase *tc)
{
  return (enum dc_color_depth) hegel_draw_int (tc, COLOR_DEPTH_UNDEFINED,
                                               COLOR_DEPTH_COUNT - 1);
}

static enum controller_dp_color_space h_draw_cspace (hegel_testcase *tc)
{
  return (enum controller_dp_color_space) hegel_draw_int (tc, CONTROLLER_DP_COLOR_SPACE_RGB,
                                                          CONTROLLER_DP_COLOR_SPACE_UDEFINED);
}

static struct tg_color h_draw_color10 (hegel_testcase *tc)
{
  struct tg_color c;
  c.color_r_cr = (uint16_t) hegel_draw_int (tc, 0, 0x3ff);
  c.color_g_y = (uint16_t) hegel_draw_int (tc, 0, 0x3ff);
  c.color_b_cb = (uint16_t) hegel_draw_int (tc, 0, 0x3ff);
  return c;
}

/* dc_color_depth -> bits per component the DPG is programmed for (8 for the
** depths the DPG has no format for, as the driver's default case does). */
static unsigned h_dst_bpc (enum dc_color_depth d)
{
  switch (d) {
  case COLOR_DEPTH_666: return 6;
  case COLOR_DEPTH_888: return 8;
  case COLOR_DEPTH_101010: return 10;
  case COLOR_DEPTH_121212: return 12;
  default: return 8;
  }
}

static enum test_pattern_color_format h_bit_depth (enum dc_color_depth d)
{
  switch (h_dst_bpc (d)) {
  case 6: return TEST_PATTERN_COLOR_FORMAT_BPC_6;
  case 10: return TEST_PATTERN_COLOR_FORMAT_BPC_10;
  case 12: return TEST_PATTERN_COLOR_FORMAT_BPC_12;
  default: return TEST_PATTERN_COLOR_FORMAT_BPC_8;
  }
}

#endif
