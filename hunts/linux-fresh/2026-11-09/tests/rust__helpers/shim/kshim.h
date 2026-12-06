/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Force-included (-include) before every test TU of rust__helpers.
**
** It pulls the libc headers first (so their include guards are set before
** any kernel header can shadow a name), then supplies the minimum of the
** kernel's compiler / types / bug vocabulary in userspace terms.  Only
** names glibc never includes live under shim/linux and shim/asm; everything
** else resolves to the system's uapi headers or, last (-idirafter), to the
** kernel's own include/.  Written from scratch, no kernel text copied. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <errno.h>
#include <linux/types.h>          /* system uapi: __u8 .. __s64 */

/* glibc's <endian.h> defines __BIG_ENDIAN as a constant even on
** little-endian hosts; the kernel tests it with #ifdef. */
#undef __BIG_ENDIAN

void hegel_fail (const char * msg);   /* same prototype as hegel_c.h */

typedef __u8  u8;
typedef __u16 u16;
typedef __u32 u32;
typedef __u64 u64;
typedef __s8  s8;
typedef __s16 s16;
typedef __s32 s32;
typedef __s64 s64;
#ifdef __SIZEOF_INT128__
typedef unsigned __int128 u128;
typedef __int128 s128;
#endif
typedef unsigned int gfp_t;
typedef u64 phys_addr_t;
typedef u64 dma_addr_t;

/* From the kernel's <linux/types.h>, which the system's uapi one shadows. */
struct list_head { struct list_head * next, * prev; };
struct hlist_head { struct hlist_node * first; };
struct hlist_node { struct hlist_node * next, ** pprev; };

#define BITS_PER_LONG       64
#define BITS_PER_LONG_LONG  64
#define BITS_PER_BYTE       8
#define BITS_PER_TYPE(t)    (sizeof (t) * BITS_PER_BYTE)

/* ---- compiler attributes ---- */
#undef __always_inline
#define __always_inline     inline __attribute__ ((__always_inline__))
#undef noinline
#define noinline            __attribute__ ((__noinline__))
#undef __must_check
#define __must_check        __attribute__ ((__warn_unused_result__))
#undef __maybe_unused
#define __maybe_unused      __attribute__ ((__unused__))
#undef __always_unused
#define __always_unused     __attribute__ ((__unused__))
#undef __used
#define __used              __attribute__ ((__used__))
#undef __pure
#define __pure              __attribute__ ((__pure__))
#undef __noreturn
#define __noreturn          __attribute__ ((__noreturn__))
#undef __cold
#define __cold              __attribute__ ((__cold__))
#undef __printf
#define __printf(a, b)      __attribute__ ((format (printf, a, b)))
#undef fallthrough
#define fallthrough         __attribute__ ((__fallthrough__))
#define __realloc_size(...)
#define __alloc_size(...)
#define __force
#define __user
#define __iomem
#define __percpu
#define __rcu
#define __kernel
#define __safe
#define __private
#define __bitwise
#define __acquires(...)
#define __releases(...)
#define __must_hold(...)
#define __cond_acquires(...)
#define __cond_releases(...)
#define __no_context_analysis
#define __context_unsafe(...)
#define __guarded_by(...)
#define __pt_guarded_by(...)
#define __preserve_most
#define __init
#define __exit

#undef likely
#undef unlikely
#define likely(x)    __builtin_expect (!!(x), 1)
#define unlikely(x)  __builtin_expect (!!(x), 0)

#define barrier()          __asm__ __volatile__ ("" ::: "memory")
#define READ_ONCE(x)       (*(const volatile __typeof__ (x) *) &(x))
#define WRITE_ONCE(x, val) do { *(volatile __typeof__ (x) *) &(x) = (val); } while (0)
#define __same_type(a, b)  __builtin_types_compatible_p (typeof (a), typeof (b))
#define OPTIMIZER_HIDE_VAR(var) __asm__ ("" : "=r" (var) : "0" (var))
#define statically_true(x) (__builtin_constant_p (x) && (x))
#define TYPEOF_UNQUAL(exp) __typeof_unqual__ (exp)

#define smp_mb()            __atomic_thread_fence (__ATOMIC_SEQ_CST)
#define smp_rmb()           __atomic_thread_fence (__ATOMIC_ACQUIRE)
#define smp_wmb()           __atomic_thread_fence (__ATOMIC_RELEASE)
#define smp_store_release(p, v) __atomic_store_n ((p), (v), __ATOMIC_RELEASE)
#define smp_load_acquire(p)     __atomic_load_n ((p), __ATOMIC_ACQUIRE)
#define smp_acquire__after_ctrl_dep() smp_rmb ()

/* ---- build-time checks ---- */
#define BUILD_BUG_ON_ZERO(e)  ((int) (sizeof (struct { int : (-!!(e)); })))
#define BUILD_BUG_ON(cond)    ((void) sizeof (char[1 - 2 * !!(cond)]))
#define BUILD_BUG_ON_MSG(cond, msg) BUILD_BUG_ON (cond)
#define BUILD_BUG()           ((void) 0)
#undef static_assert
#define kshim__static_assert(expr, msg, ...) _Static_assert (expr, msg)
#define static_assert(expr, ...) kshim__static_assert (expr, ##__VA_ARGS__, #expr)

#define ARRAY_SIZE(arr) (sizeof (arr) / sizeof ((arr)[0]))

/* IS_ENABLED(CONFIG_X): 1 iff CONFIG_X is #defined to 1 (the usual
** placeholder idiom, written out here). */
#define KSHIM_ARG_PLACEHOLDER_1 0,
#define kshim_second(ignored, val, ...) val
#define kshim_is_defined(x)   kshim_is_defined_(x)
#define kshim_is_defined_(v)  kshim_is_defined__(KSHIM_ARG_PLACEHOLDER_##v)
#define kshim_is_defined__(a) kshim_second (a 1, 0, 0)
#define IS_ENABLED(option)    kshim_is_defined (option)
#define IS_BUILTIN(option)    kshim_is_defined (option)
#define IS_MODULE(option)     0
#define IS_REACHABLE(option)  kshim_is_defined (option)

/* ---- exports / printk ---- */
#define EXPORT_SYMBOL(s)
#define EXPORT_SYMBOL_GPL(s)
#define EXPORT_SYMBOL_NS(s, ns)
#define EXPORT_SYMBOL_NS_GPL(s, ns)
#define EXPORT_SYMBOL_FOR_MODULES(s, m)

#define KERN_ERR     ""
#define KERN_WARNING ""
#define KERN_INFO    ""
#define KERN_DEBUG   ""
#define printk(...)   fprintf (stderr, __VA_ARGS__)
#define pr_err(...)   fprintf (stderr, __VA_ARGS__)
#define pr_warn(...)  fprintf (stderr, __VA_ARGS__)
#define pr_info(...)  ((void) 0)
#define pr_debug(...) ((void) 0)
#define pr_cont(...)  ((void) 0)

/* ---- WARN / BUG ----
** Every WARN counts in kshim_warn_count.  While kshim_warn_fatal is set
** (the default) a WARN fails the test: a WARN reached by valid input is a
** finding.  Tests whose contract includes a WARN (refcount saturation)
** clear kshim_warn_fatal and check the counter against their model.
** WARN_ONCE counts every time (not once per site), so a model can follow. */
static int kshim_warn_count __attribute__ ((unused));
static int kshim_warn_fatal __attribute__ ((unused)) = 1;

static inline __attribute__ ((unused)) void
kshim_warn_hit (const char * file, int line)
{
  kshim_warn_count++;
  if (kshim_warn_fatal) {
    char m[256];
    snprintf (m, sizeof m, "kernel WARN reached at %s:%d", file, line);
    hegel_fail (m);
  }
}

#define WARN_ON(cond) ({ int __kw = !!(cond); \
                         if (unlikely (__kw)) kshim_warn_hit (__FILE__, __LINE__); \
                         unlikely (__kw); })
#define WARN(cond, ...)         WARN_ON (cond)
#define WARN_ONCE(cond, ...)    WARN_ON (cond)
#define WARN_ON_ONCE(cond)      WARN_ON (cond)
#define WARN_TAINT(cond, t, ...) WARN_ON (cond)
#define BUG()        do { fprintf (stderr, "kernel BUG at %s:%d\n", __FILE__, __LINE__); \
                          abort (); } while (0)
#define BUG_ON(cond) do { if (unlikely (cond)) BUG (); } while (0)
/* CONFIG_BUG_ON_DATA_CORRUPTION off: a detected corruption WARNs. */
#define CHECK_DATA_CORRUPTION(condition, addr, fmt, ...) \
  ({ bool __kcorrupt = unlikely (condition); \
     if (__kcorrupt) WARN (1, fmt, ##__VA_ARGS__); \
     __kcorrupt; })
#define mem_dump_obj(p) ((void) (p))

#endif /* KSHIM_H */
