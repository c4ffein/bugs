/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Userspace stand-ins for what arch/arm/mach-hisi/platmcpm.c (HiP04 multi-
** cluster SMP bring-up / hotplug) needs.  Include order in a test:
**
**   #include "hisi_shim.h"
**   #include "arch/arm/mach-hisi/platmcpm.c"
**   #include "hisi_model.h"
**
** Registers are plain memory (sysctrl, fabric, relocation window); writes to
** SC_CPU_RESET_REQ / _DREQ drive a small reset-status model (hisi_model.h).
** The device tree is three fake nodes whose presence and failures are set by
** the test through hisi_cfg.  Locks count holders and fail on misuse.
** BUG() fails the test.  wfi() parks the dying CPU by longjmp-ing back to
** hisi_call_die().
*/
#ifndef HISI_SHIM_H
#define HISI_SHIM_H

#include <errno.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

#define CONFIG_HOTPLUG_CPU 1

typedef uint32_t u32;
typedef uint64_t u64;
typedef u32 phys_addr_t;
typedef u64 resource_size_t;

#define __init
#define __initconst
#define __iomem
#define early_initcall(fn) extern int hisi_early_initcall_unused

#define pr_err(...) do { if (0) fprintf (stderr, __VA_ARGS__); } while (0)

/* ---- BUG ---- */
static char hisi_bug_origin[256];
__attribute__((noreturn)) static void hisi_bug (const char *file, int line)
{
  snprintf (hisi_bug_origin, sizeof hisi_bug_origin, "BUG() at %s:%d", file, line);
  hegel_fail_with_origin (hisi_bug_origin, hisi_bug_origin);
  abort ();
}
#define BUG() hisi_bug (__FILE__, __LINE__)
#define BUG_ON(c) do { if (c) BUG (); } while (0)

/* ---- spinlocks: count holders, fail on misuse ---- */
typedef struct { int held; } spinlock_t;
#define DEFINE_SPINLOCK(x) spinlock_t x = { 0 }
static int hisi_locks_held;
static inline void hisi_lock (spinlock_t *l)
{
  if (l->held)
    hegel_fail_with_origin ("hisi_shim: lock taken twice", "spin_lock on a held lock (deadlock)");
  l->held = 1;
  hisi_locks_held++;
}
static inline void hisi_unlock (spinlock_t *l)
{
  if (!l->held)
    hegel_fail_with_origin ("hisi_shim: unlock of unheld lock", "spin_unlock on an unheld lock");
  l->held = 0;
  hisi_locks_held--;
}
#define spin_lock(l)        hisi_lock (l)
#define spin_unlock(l)      hisi_unlock (l)
#define spin_lock_irq(l)    hisi_lock (l)
#define spin_unlock_irq(l)  hisi_unlock (l)

/* ---- polling and delays ---- */
static unsigned long hisi_spin;          /* cpu_relax() calls since hisi_spin = 0 */
static unsigned long hisi_msleeps;
static inline void cpu_relax (void)
{
  if (++hisi_spin > 1000000)
    hegel_fail_with_origin ("hisi_shim: polling loop never ends",
                            "cpu_relax() called more than 1e6 times: a polling loop does not end");
}
#define udelay(n) ((void) (n))
static inline void msleep (unsigned int ms) { (void) ms; hisi_msleeps++; }

/* ---- MMIO (memory-backed; writel_relaxed is defined in hisi_model.h) ---- */
#define HISI_SYSCTRL_SIZE 0x2000
#define HISI_FABRIC_SIZE  0x100
#define HISI_RELOC_SIZE   0x1000
static u32 hisi_sysctrl_mem[HISI_SYSCTRL_SIZE / 4];
static u32 hisi_fabric_mem[HISI_FABRIC_SIZE / 4];
static u32 hisi_reloc_mem[HISI_RELOC_SIZE / 4];
static unsigned long hisi_mmio_writes;
static inline u32 readl_relaxed (const void *addr) { return *(const u32 *) addr; }
static void writel_relaxed (u32 val, void *addr);

/* ---- CPU topology ---- */
#define HISI_MAX_LCPUS 17                 /* 16 slots + one spare for out-of-range mpidrs */
static u32 hisi_logical_map[HISI_MAX_LCPUS];
static u32 hisi_boot_mpidr;
#define cpu_logical_map(c) (hisi_logical_map[(c)])
#define MPIDR_LEVEL_BITS 8
#define MPIDR_LEVEL_MASK ((1 << MPIDR_LEVEL_BITS) - 1)
#define MPIDR_AFFINITY_LEVEL(mpidr, level) \
  (((mpidr) >> (MPIDR_LEVEL_BITS * (level))) & MPIDR_LEVEL_MASK)
static inline unsigned int read_cpuid_mpidr (void) { return hisi_boot_mpidr; }

struct task_struct;
static unsigned long hisi_ipis[HISI_MAX_LCPUS];
#define cpumask_of(c) (c)
static inline void arch_send_wakeup_ipi_mask (unsigned int cpu)
{
  if (cpu < HISI_MAX_LCPUS) hisi_ipis[cpu]++;
}

/* ---- cache / power-down ---- */
static const char *hisi_flush_level;     /* "all" / "louis" from the last flush */
static void hisi_flush (const char *level);
#define v7_exit_coherency_flush(level) hisi_flush (#level)
__attribute__((noreturn)) static void hisi_wfi (void);
#define wfi() hisi_wfi ()
#define sync_cache_w(p) ((void) (p))
#define HISI_SECONDARY_STARTUP_PA 0x00108000u
#define __pa_symbol(x) ((u32) HISI_SECONDARY_STARTUP_PA)

/* ---- smp ops ---- */
struct smp_operations {
  int  (*smp_boot_secondary) (unsigned int cpu, struct task_struct *idle);
  void (*cpu_die) (unsigned int cpu);
  int  (*cpu_kill) (unsigned int cpu);
};
static const struct smp_operations *hisi_ops;
static inline void smp_set_ops (const struct smp_operations *ops) { hisi_ops = ops; }

/* ---- device tree, memblock, ioremap ---- */
struct device_node { const char *compatible; int refcount; };
struct resource { resource_size_t start, end; };

struct hisi_dt_cfg {
  bool has_bootwrapper, has_sctl, has_fab;
  int  boot_method_err;      /* 0 = property present */
  int  memblock_err;         /* 0 = reserve succeeds */
  bool ioremap_ok, sctl_iomap_ok, fab_iomap_ok;
  int  fab_res_err;
  u32  boot_method[4];
  u64  fab_phys;
};
static struct hisi_dt_cfg hisi_cfg;
static struct device_node hisi_np_boot = { "hisilicon,hip04-bootwrapper", 0 };
static struct device_node hisi_np_sctl = { "hisilicon,sysctrl", 0 };
static struct device_node hisi_np_fab  = { "hisilicon,hip04-fabric", 0 };

static inline void of_node_put (struct device_node *np) { if (np) np->refcount--; }
static inline struct device_node *of_find_compatible_node (struct device_node *from,
                                                           const char *type,
                                                           const char *compat)
{
  struct device_node *np = NULL;
  (void) type;
  of_node_put (from);     /* kernel semantics: drops the ref on `from` */
  if (!strcmp (compat, hisi_np_boot.compatible) && hisi_cfg.has_bootwrapper) np = &hisi_np_boot;
  if (!strcmp (compat, hisi_np_sctl.compatible) && hisi_cfg.has_sctl) np = &hisi_np_sctl;
  if (!strcmp (compat, hisi_np_fab.compatible) && hisi_cfg.has_fab) np = &hisi_np_fab;
  if (np) np->refcount++;
  return np;
}
static inline int of_property_read_u32_array (const struct device_node *np, const char *name,
                                              u32 *out, size_t n)
{
  if (np != &hisi_np_boot || strcmp (name, "boot-method") || n != 4)
    return -EINVAL;
  if (hisi_cfg.boot_method_err) return hisi_cfg.boot_method_err;
  memcpy (out, hisi_cfg.boot_method, 4 * sizeof (u32));
  return 0;
}

static int hisi_reserved;                 /* net memblock_reserve - memblock_phys_free */
static inline int memblock_reserve (phys_addr_t base, phys_addr_t size)
{
  (void) base; (void) size;
  if (hisi_cfg.memblock_err) return hisi_cfg.memblock_err;
  hisi_reserved++;
  return 0;
}
static inline int memblock_phys_free (phys_addr_t base, phys_addr_t size)
{
  (void) base; (void) size;
  hisi_reserved--;
  return 0;
}

enum { HISI_MAP_RELOC, HISI_MAP_SCTL, HISI_MAP_FAB, HISI_MAP_N };
static int hisi_mapped[HISI_MAP_N];
static inline void *ioremap (phys_addr_t phys, size_t size)
{
  (void) phys; (void) size;
  if (!hisi_cfg.ioremap_ok) return NULL;
  hisi_mapped[HISI_MAP_RELOC]++;
  return hisi_reloc_mem;
}
static inline void *of_iomap (struct device_node *np, int index)
{
  if (index != 0) return NULL;
  if (np == &hisi_np_sctl && hisi_cfg.sctl_iomap_ok) {
    hisi_mapped[HISI_MAP_SCTL]++;
    return hisi_sysctrl_mem;
  }
  if (np == &hisi_np_fab && hisi_cfg.fab_iomap_ok) {
    hisi_mapped[HISI_MAP_FAB]++;
    return hisi_fabric_mem;
  }
  return NULL;
}
static inline void iounmap (void *addr)
{
  int k = addr == (void *) hisi_reloc_mem ? HISI_MAP_RELOC
        : addr == (void *) hisi_sysctrl_mem ? HISI_MAP_SCTL
        : addr == (void *) hisi_fabric_mem ? HISI_MAP_FAB : -1;
  if (k < 0 || hisi_mapped[k] <= 0)
    hegel_fail_with_origin ("hisi_shim: iounmap of an unmapped address",
                            "iounmap of an address that is not mapped (double unmap?)");
  hisi_mapped[k]--;
}
static inline int of_address_to_resource (struct device_node *np, int index, struct resource *r)
{
  if (np != &hisi_np_fab || index != 0) return -EINVAL;
  if (hisi_cfg.fab_res_err) return hisi_cfg.fab_res_err;
  r->start = hisi_cfg.fab_phys;
  r->end = hisi_cfg.fab_phys + 0xfff;
  return 0;
}

/* platmcpm.c's only inline assembly (an A15 L2-prefetch disable in the
** last-man path of hip04_cpu_die) is ARM-only.  `volatile(...)` as a
** function-like macro swallows its operand list and `asm` vanishes, leaving
** an empty statement; both are #undef'd in hisi_model.h right after the
** include.  No other `asm` or `volatile (` appears in platmcpm.c. */
#define asm
#define volatile(...)

#endif /* HISI_SHIM_H */
