/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for arch/riscv/include/asm/alternative.h (values match v7.4-rc2). */
#ifndef SHIM_ASM_ALTERNATIVE_H
#define SHIM_ASM_ALTERNATIVE_H
#include <stdint.h>
#define RISCV_ALTERNATIVES_BOOT        0
#define RISCV_ALTERNATIVES_MODULE      1
#define RISCV_ALTERNATIVES_EARLY_BOOT  2
struct alt_entry {
  int32_t  old_offset;
  int32_t  alt_offset;
  uint16_t vendor_id;
  uint16_t alt_len;
  uint32_t patch_id;
};
void andes_errata_patch_func (struct alt_entry *begin, struct alt_entry *end,
                              unsigned long archid, unsigned long impid,
                              unsigned int stage);
#endif
