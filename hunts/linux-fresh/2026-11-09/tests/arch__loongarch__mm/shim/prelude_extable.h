/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Everything arch/loongarch/mm/extable.c needs.  struct pt_regs,
** struct exception_table_entry, EX_TYPE_* and EX_DATA_REG_* come from the
** real asm/ptrace.h, asm/extable.h and asm/asm-extable.h; the test
** defines search_exception_tables(). */
#ifndef H26_LA_PRELUDE_EXTABLE_H
#define H26_LA_PRELUDE_EXTABLE_H

#include "kbase.h"

#define __stringify_1(x...) #x
#define __stringify(x...)   __stringify_1 (x)

#include <asm/loongarch.h>     /* real: CSR_PRMD_PIE, PLV_MASK for ptrace.h inlines */
#include <asm/ptrace.h>        /* real: struct pt_regs, MAX_REG_OFFSET */
#include <asm/extable.h>       /* real: struct exception_table_entry, ex_handler_bpf stub */

const struct exception_table_entry *search_exception_tables (unsigned long addr);

#endif
