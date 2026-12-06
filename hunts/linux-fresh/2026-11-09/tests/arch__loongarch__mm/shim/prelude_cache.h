/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Everything arch/loongarch/mm/cache.c needs, for an x86 userspace build.
** The CPUCFG constants, struct cache_desc / cpuinfo_loongarch and the page
** table bits come from the real kernel headers (asm/loongarch.h,
** asm/cpu-info.h, asm/pgtable-bits.h, found through
** -I$(KERNEL)/arch/loongarch/include); the hardware hooks are test
** doubles the including test defines:
**   unsigned int __cpucfg (unsigned int reg);           (CPUCFG reads)
**   void flush_cache_line (int leaf, unsigned long addr);  (cacop)
**   void set_merr_handler (unsigned long, void *, unsigned long);
**   struct cpuinfo_loongarch cpu_data[1];
**   struct loongson_system_configuration loongson_sysconf; */
#ifndef H26_LA_PRELUDE_CACHE_H
#define H26_LA_PRELUDE_CACHE_H

#include "kbase.h"

/* linux/cacheinfo.h: enum cache_type values */
#define CACHE_TYPE_NOCACHE  0
#define CACHE_TYPE_INST     BIT (0)
#define CACHE_TYPE_DATA     BIT (1)
#define CACHE_TYPE_UNIFIED  BIT (2)

/* asm/bootinfo.h */
struct loongson_system_configuration { int nr_nodes; };
extern struct loongson_system_configuration loongson_sysconf;

/* asm/numa.h */
#define NODE_ADDRSPACE_SHIFT 44

/* asm/cpu.h: value is irrelevant to the tests */
#define LOONGARCH_CPU_PREFETCH BIT_ULL (20)

#define smp_processor_id() 0
#define raw_smp_processor_id() 0

/* asm/setup.h */
void set_merr_handler (unsigned long offset, void *addr, unsigned long len);

/* linux/mm.h + linux/pgtable.h pieces for protection_map */
typedef struct { unsigned long pgprot; } pgprot_t;
#define __pgprot(x)   ((pgprot_t) { (x) })   /* as the kernel: GNU C allows it in static initializers */
#define pgprot_val(x) ((x).pgprot)
typedef unsigned long vm_flags_t;
#define VM_NONE   0x0UL
#define VM_READ   0x1UL
#define VM_WRITE  0x2UL
#define VM_EXEC   0x4UL
#define VM_SHARED 0x8UL
/* Same body as linux/pgtable.h's DECLARE_VM_GET_PAGE_PROT. */
#define DECLARE_VM_GET_PAGE_PROT \
  pgprot_t vm_get_page_prot (vm_flags_t vm_flags) \
  { return protection_map[vm_flags & (VM_READ | VM_WRITE | VM_EXEC | VM_SHARED)]; }

#include <asm/loongarch.h>     /* real: CPUCFG16/17 fields, PLV_*, CSR_DMW0_BASE */
#include <asm/pgtable-bits.h>  /* real: _PAGE_* bits */
#include <asm/cpu-info.h>      /* real: struct cache_desc, cpu_data, CACHE_* flags */

/* asm/cacheflush.h: the three predicates cache.c uses, and the cacop hook */
static inline bool cache_present (struct cache_desc *c) { return c->flags & CACHE_PRESENT; }
static inline bool cache_private (struct cache_desc *c) { return c->flags & CACHE_PRIVATE; }
static inline bool cache_inclusive (struct cache_desc *c) { return c->flags & CACHE_INCLUSIVE; }
void flush_cache_line (int leaf, unsigned long addr);

#endif
