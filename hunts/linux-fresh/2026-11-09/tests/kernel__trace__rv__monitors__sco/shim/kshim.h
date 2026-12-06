/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the kernel facilities reached by
** kernel/trace/rv/monitors/sco/sco.c and include/rv/da_monitor.h
** (RV_MON_PER_CPU flavour).  Every linux/... header under shim/ just
** includes this file.  Per-CPU data is an array of SHIM_NR_CPUS entries;
** "the current CPU" is shim_cur_cpu, set by the test. */
#ifndef SCO_KSHIM_H
#define SCO_KSHIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "hegel_c.h"

#define CONFIG_RV 1
#define CONFIG_RV_REACTORS 1
#define CONFIG_RV_PER_TASK_MONITORS 2
#define IS_ENABLED(x) 0
#define IS_REACHABLE(x) 0

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define __printf(a, b) __attribute__ ((format (printf, a, b)))
#define __init
#define __exit
#define __read_mostly

#define SHIM_CONCAT_(a, b) a##b
#define CONCATENATE(a, b) SHIM_CONCAT_ (a, b)
#define __stringify_1(x...) #x
#define __stringify(x...) __stringify_1 (x)

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#endif
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

#define READ_ONCE(x)     (*(const volatile __typeof__ (x) *) &(x))
#define WRITE_ONCE(x, v) (*(volatile __typeof__ (x) *) &(x) = (v))
#define smp_store_release(p, v) do { *(p) = (v); } while (0)
#define smp_load_acquire(p)     (*(p))

/* ---- try_cmpxchg with an optional "another CPU wrote first" hook ----
** shim_race_hook, when set, is called before each compare; a return
** value >= 0 is stored into *ptr first (a concurrent writer). */
static int (*shim_race_hook) (unsigned int * ptr);
static int shim_cmpxchg_calls;

static inline bool shim_try_cmpxchg_uint (unsigned int * ptr, unsigned int * old,
                                          unsigned int nv)
{
  shim_cmpxchg_calls++;
  if (shim_race_hook) {
    int r = shim_race_hook (ptr);
    if (r >= 0)
      *ptr = (unsigned int) r;
  }
  if (*ptr == *old) {
    *ptr = nv;
    return true;
  }
  *old = *ptr;
  return false;
}
#define try_cmpxchg(ptr, oldp, nv) \
  shim_try_cmpxchg_uint ((unsigned int *) (ptr), (unsigned int *) (oldp), (unsigned int) (nv))

/* ---- printk / WARN / BUG ---- */
static int shim_pr_warn_count;
#define pr_warn(...) (shim_pr_warn_count++, fprintf (stderr, __VA_ARGS__))
#define pr_info(...) ((void) 0)
#define pr_err(...)  fprintf (stderr, __VA_ARGS__)

static inline void shim_on_warn (const char * file, int line)
{
  char b[256];
  snprintf (b, sizeof b, "kernel WARN reached at %s:%d", file, line);
  hegel_fail (b);
}
#define WARN_ON(cond) ({ int __w = !!(cond); if (__w) shim_on_warn (__FILE__, __LINE__); __w; })
#define WARN_ON_ONCE(cond) WARN_ON (cond)
#define WARN_ONCE(cond, ...) WARN_ON (cond)
#define WARN(cond, ...) WARN_ON (cond)
#define BUG_ON(cond) do { if (cond) __builtin_trap (); } while (0)

/* ---- cleanup guards: no-ops (single-threaded harness) ---- */
#define guard(name) shim_guard_##name
static inline void shim_guard_migrate (void) {}
static inline void shim_guard_rcu (void) {}

/* ---- per-CPU ---- */
#define SHIM_NR_CPUS 4
static int  shim_cur_cpu;
static bool shim_cpu_online[SHIM_NR_CPUS] = { 1, 1, 1, 1 };
#define DEFINE_PER_CPU(type, name) type name[SHIM_NR_CPUS]
#define this_cpu_ptr(ptr)       (&(*(ptr))[shim_cur_cpu])
#define per_cpu_ptr(ptr, cpu)   (&(*(ptr))[(cpu)])
#define cpu_online_mask ((void *) 0)
#define for_each_cpu(cpu, mask) \
  for ((cpu) = 0; (cpu) < SHIM_NR_CPUS; (cpu)++) \
    if (!shim_cpu_online[(cpu)]) {} else
#define for_each_present_cpu(cpu) for ((cpu) = 0; (cpu) < SHIM_NR_CPUS; (cpu)++)

/* ---- misc types ---- */
struct list_head { struct list_head * next, * prev; };
struct dentry;
struct task_struct { int pid; };
static inline void tracepoint_synchronize_unregister (void) {}

/* ---- module glue ---- */
#define MODULE_LICENSE(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define module_init(fn) \
  static int (*shim_module_init_fn) (void) __attribute__ ((unused)) = fn;
#define module_exit(fn) \
  static void (*shim_module_exit_fn) (void) __attribute__ ((unused)) = fn;

#endif /* SCO_KSHIM_H */
