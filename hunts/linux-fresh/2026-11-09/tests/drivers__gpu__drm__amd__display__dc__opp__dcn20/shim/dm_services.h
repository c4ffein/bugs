/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for dc/dm_services.h: register access entry points, which the
** test harness (opp_harness.h) implements over a fake register file. */
#ifndef SHIM_DM_SERVICES_H
#define SHIM_DM_SERVICES_H

#include <stdint.h>
#include <stdbool.h>
#include "core_types.h"

/* ASSERT in DC is a debug WARN: the harness counts it and fails the case. */
void shim_dc_assert_failed (const char *expr, const char *file, int line);
#define ASSERT(expr) \
  do { if (!(expr)) shim_dc_assert_failed (#expr, __FILE__, __LINE__); } while (0)
#define BREAK_TO_DEBUGGER() shim_dc_assert_failed ("BREAK_TO_DEBUGGER", __FILE__, __LINE__)

uint32_t dm_read_reg_func (const struct dc_context *ctx, uint32_t address,
                           const char *func_name);
void dm_write_reg_func (const struct dc_context *ctx, uint32_t address,
                        uint32_t value, const char *func_name);

#define dm_read_reg(ctx, address) dm_read_reg_func (ctx, address, __func__)
#define dm_write_reg(ctx, address, value) dm_write_reg_func (ctx, address, value, __func__)

uint32_t generic_reg_set_ex (const struct dc_context *ctx,
                             uint32_t addr, uint32_t reg_val, int n,
                             uint8_t shift1, uint32_t mask1, uint32_t field_value1, ...);

uint32_t generic_reg_update_ex (const struct dc_context *ctx,
                                uint32_t addr, int n,
                                uint8_t shift1, uint32_t mask1, uint32_t field_value1, ...);

#define FD(reg_field) reg_field ## __SHIFT, reg_field ## _MASK

#endif
