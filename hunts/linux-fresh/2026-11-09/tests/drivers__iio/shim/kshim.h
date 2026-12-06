/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* kshim.h — the userspace stand-in for every kernel header that the
** drivers/iio sources (industrialio-gts-helper.c, inkern.c,
** industrialio-core.c) and lib/kstrtox.c include.  Every shim/linux/X.h is
** a one-line include of this file.  Written from the documented semantics
** of each kernel API, not copied: allocators map onto libc, locks are
** no-ops, the device model is inert, sysfs_emit_at / seq_buf follow
** fs/sysfs/file.c and lib/seq_buf.c's contracts (PAGE_SIZE clamp, overflow
** flag).  A WARN reached from the code under test fails the hegel case.
**
** All system headers are included here, before any function-like macro
** that shadows a libc name (abs, min, max, _tolower). */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <time.h>
#include <sys/types.h>

#include "hegel_c.h"

#ifndef NAME_MAX
#define NAME_MAX 255
#endif

/* No CONFIG_* option is set in these builds. */
#define IS_ENABLED(option) 0
#define IS_BUILTIN(option) 0
#define IS_MODULE(option) 0
#define IS_REACHABLE(option) 0

/* ---- kernel-only errno values ---- */
#ifndef ERESTARTSYS
#define ERESTARTSYS 512
#endif
#ifndef ENOIOCTLCMD
#define ENOIOCTLCMD 515
#endif
#ifndef EPROBE_DEFER
#define EPROBE_DEFER 517
#endif
#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif

/* ---- types ---- */
typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed char        s8;
typedef short              s16;
typedef int                s32;
typedef long long          s64;
typedef u8  __u8;
typedef u16 __u16;
typedef u32 __u32;
typedef u64 __u64;
typedef s8  __s8;
typedef s16 __s16;
typedef s32 __s32;
typedef s64 __s64;
typedef u16 __le16;
typedef u16 __be16;
typedef u32 __le32;
typedef u32 __be32;
typedef u64 __le64;
typedef u64 __be64;
typedef unsigned int gfp_t;
typedef unsigned int __poll_t;
typedef unsigned short umode_t;
typedef s64 ktime_t;
typedef struct { int counter; } atomic_t;

#define __bitwise
#define __force
#define __user
#define __iomem
#define __kernel
#define __rcu
#define __percpu
#define __init
#define __exit
#define __initdata
#define __initconst
#define __ro_after_init
#define __must_check __attribute__((warn_unused_result))
#ifndef __always_inline
#define __always_inline inline __attribute__((always_inline))
#endif
#define noinline __attribute__((noinline))
#define __maybe_unused __attribute__((unused))
#define __always_unused __attribute__((unused))
#define __used __attribute__((used))
#define __aligned(x) __attribute__((aligned(x)))
#define __packed __attribute__((packed))
#define __printf(a, b) __attribute__((format(printf, a, b)))
#define __scanf(a, b) __attribute__((format(scanf, a, b)))
#define __cold
#define __pure
#define __nonstring
#define __counted_by(x)
#define __counted_by_ptr(x)
#define __counted_by_le(x)
#define __acquires(x)
#define __releases(x)
#define __must_hold(x)
#define __cond_acquires(x)
#define __private
#define ACCESS_PRIVATE(p, member) ((p)->member)
#define fallthrough __attribute__((__fallthrough__))
#define likely(x) __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define barrier() __asm__ __volatile__("" ::: "memory")
#ifndef static_assert
#define static_assert(expr, ...) _Static_assert(expr, #expr)
#endif
#define BUILD_BUG_ON(c) ((void)sizeof(char[1 - 2 * !!(c)]))
#define BUILD_BUG_ON_ZERO(c) 0
#define __same_type(a, b) __builtin_types_compatible_p(__typeof__(a), __typeof__(b))
#define __is_constexpr(x) __builtin_constant_p(x)

/* ---- WARN / BUG: reached from valid input = a finding ---- */
static inline void kshim_warn (const char * file, int line, const char * what)
{
  char buf[256];
  snprintf (buf, sizeof buf, "kernel WARN at %s:%d: %s", file, line, what);
  hegel_fail_with_origin (buf, buf);
}
#define WARN_ON(c) ({ int __w = !!(c); if (__w) kshim_warn (__FILE__, __LINE__, #c); __w; })
#define WARN_ON_ONCE(c) WARN_ON(c)
#define WARN(c, ...) WARN_ON(c)
#define WARN_ONCE(c, ...) WARN_ON(c)
#define BUG() abort ()
#define BUG_ON(c) do { if (c) abort (); } while (0)

/* ---- printk ---- */
#ifndef pr_fmt
#define pr_fmt(fmt) fmt
#endif
#define kshim_noprint(...) ((void)0)
#define printk(...) kshim_noprint (__VA_ARGS__)
#define pr_err(...) kshim_noprint (__VA_ARGS__)
#define pr_warn(...) kshim_noprint (__VA_ARGS__)
#define pr_info(...) kshim_noprint (__VA_ARGS__)
#define pr_debug(...) kshim_noprint (__VA_ARGS__)
#define pr_notice(...) kshim_noprint (__VA_ARGS__)
#define dev_err(d, ...) kshim_noprint (d)
#define dev_warn(d, ...) kshim_noprint (d)
#define dev_info(d, ...) kshim_noprint (d)
#define dev_dbg(d, ...) kshim_noprint (d)
#define dev_notice(d, ...) kshim_noprint (d)
#define dev_err_probe(d, err, ...) (err)

/* ---- module / export ---- */
struct module { int unused; };
#define THIS_MODULE ((struct module *)0)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define EXPORT_SYMBOL_NS(x, ns)
#define EXPORT_SYMBOL_NS_GPL(x, ns)
#define EXPORT_SYMBOL_IF_KUNIT(x)
#define MODULE_LICENSE(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_IMPORT_NS(x)
#define module_init(fn)
#define module_exit(fn)
#define subsys_initcall(fn)

/* ---- arithmetic helpers ---- */
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BITS_PER_LONG 64
#define BITS_PER_BYTE 8
#define BIT(n) (1UL << (n))
#define BIT_ULL(n) (1ULL << (n))
#define GENMASK(h, l) (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define BITS_TO_LONGS(nr) DIV_ROUND_UP(nr, BITS_PER_LONG)
#define ALIGN(x, a) (((x) + ((__typeof__(x))(a) - 1)) & ~((__typeof__(x))(a) - 1))
#define IS_ALIGNED(x, a) (((x) & ((__typeof__(x))(a) - 1)) == 0)
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#define min(a, b) ({ __typeof__(a) __a = (a); __typeof__(b) __b = (b); __a < __b ? __a : __b; })
#define max(a, b) ({ __typeof__(a) __a = (a); __typeof__(b) __b = (b); __a > __b ? __a : __b; })
#define min_t(t, a, b) ({ t __a = (a); t __b = (b); __a < __b ? __a : __b; })
#define max_t(t, a, b) ({ t __a = (a); t __b = (b); __a > __b ? __a : __b; })
#define clamp(v, lo, hi) min(max(v, lo), hi)
#define clamp_t(t, v, lo, hi) min_t(t, max_t(t, v, lo), hi)
#define min_array(arr, len) ({ __typeof__(&(arr)[0]) __p = (arr); size_t __n = (len); \
    __typeof__((arr)[0] + 0) __m = __p[0]; for (size_t __i = 1; __i < __n; __i++) \
    if (__p[__i] < __m) __m = __p[__i]; __m; })
#define max_array(arr, len) ({ __typeof__(&(arr)[0]) __p = (arr); size_t __n = (len); \
    __typeof__((arr)[0] + 0) __m = __p[0]; for (size_t __i = 1; __i < __n; __i++) \
    if (__p[__i] > __m) __m = __p[__i]; __m; })
#define swap(a, b) do { __typeof__(a) __t = (a); (a) = (b); (b) = __t; } while (0)
#undef abs
#define abs(x) ({ __typeof__((x) + 0) __x = (x); __x < 0 ? -__x : __x; })
#define lower_32_bits(n) ((u32)((n) & 0xffffffff))
#define upper_32_bits(n) ((u32)(((n) >> 16) >> 16))
#define check_mul_overflow(a, b, d) __builtin_mul_overflow(a, b, d)
#define check_add_overflow(a, b, d) __builtin_add_overflow(a, b, d)
#define check_sub_overflow(a, b, d) __builtin_sub_overflow(a, b, d)
static inline size_t size_mul (size_t a, size_t b)
{
  size_t r;
  return __builtin_mul_overflow (a, b, &r) ? SIZE_MAX : r;
}
static inline size_t size_add (size_t a, size_t b)
{
  size_t r;
  return __builtin_add_overflow (a, b, &r) ? SIZE_MAX : r;
}

#define NANO  1000000000UL
#define MICRO 1000000UL
#define MILLI 1000UL
#define KILO  1000UL
#define MEGA  1000000UL
#define GIGA  1000000000UL

/* math64.h semantics (truncating C division) */
static inline u64 div64_u64 (u64 a, u64 b) { return a / b; }
static inline u64 div_u64 (u64 a, u32 b) { return a / b; }
static inline u64 div_u64_rem (u64 a, u32 b, u32 * r) { *r = a % b; return a / b; }
static inline s64 div_s64 (s64 a, s32 b) { return a / b; }
static inline s64 div_s64_rem (s64 a, s32 b, s32 * r) { *r = a % b; return a / b; }
static inline s64 div64_s64 (s64 a, s64 b) { return a / b; }
static inline s64 div64_s64_rem (s64 a, s64 b, s64 * r) { *r = a % b; return a / b; }
#define do_div(n, base) ({ u32 __base = (base); u32 __rem = (u32)((n) % __base); \
    (n) = (n) / __base; __rem; })
static inline u64 int_pow (u64 base, unsigned int exp)
{
  u64 r = 1;
  while (exp--) r *= base;
  return r;
}
/* timex.h shift_right(): arithmetic shift that rounds toward zero */
#define shift_right(x, s) ({ __typeof__(x) __x = (x); __typeof__(s) __s = (s); \
    __x < 0 ? -((-__x) >> (__s)) : __x >> (__s); })

/* ---- err.h ---- */
#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void *)(x) >= (unsigned long)-MAX_ERRNO)
static inline void * ERR_PTR (long error) { return (void *)error; }
static inline long PTR_ERR (const void * ptr) { return (long)ptr; }
static inline bool IS_ERR (const void * ptr) { return IS_ERR_VALUE ((unsigned long)ptr); }
static inline bool IS_ERR_OR_NULL (const void * ptr) { return !ptr || IS_ERR (ptr); }
static inline void * ERR_CAST (const void * ptr) { return (void *)ptr; }
static inline int PTR_ERR_OR_ZERO (const void * ptr) { return IS_ERR (ptr) ? (int)PTR_ERR (ptr) : 0; }

/* ---- container_of / lists ---- */
#define container_of(ptr, type, member) \
  ((type *)(void *)((char *)(ptr) - offsetof(type, member)))
#define container_of_const(ptr, type, member) container_of(ptr, type, member)

struct list_head { struct list_head * next, * prev; };
#define LIST_HEAD_INIT(name) { &(name), &(name) }
#define LIST_HEAD(name) struct list_head name = LIST_HEAD_INIT(name)
static inline void INIT_LIST_HEAD (struct list_head * l) { l->next = l; l->prev = l; }
static inline void kshim_list_add (struct list_head * n, struct list_head * prev,
                                   struct list_head * next)
{
  next->prev = n; n->next = next; n->prev = prev; prev->next = n;
}
static inline void list_add (struct list_head * n, struct list_head * h)
{
  kshim_list_add (n, h, h->next);
}
static inline void list_add_tail (struct list_head * n, struct list_head * h)
{
  kshim_list_add (n, h->prev, h);
}
static inline void list_del (struct list_head * e)
{
  e->next->prev = e->prev; e->prev->next = e->next;
  e->next = (struct list_head *)0x100; e->prev = (struct list_head *)0x122;
}
static inline int list_empty (const struct list_head * h) { return h->next == h; }
#define list_entry(ptr, type, member) container_of(ptr, type, member)
#define list_first_entry(ptr, type, member) list_entry((ptr)->next, type, member)
#define list_next_entry(pos, member) list_entry((pos)->member.next, __typeof__(*(pos)), member)
#define list_for_each_entry(pos, head, member) \
  for (pos = list_first_entry(head, __typeof__(*pos), member); \
       &pos->member != (head); pos = list_next_entry(pos, member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_first_entry(head, __typeof__(*pos), member), \
       n = list_next_entry(pos, member); &pos->member != (head); \
       pos = n, n = list_next_entry(n, member))

/* ---- bitops / bitmap ---- */
static inline unsigned long kshim_find_next_bit (const unsigned long * addr,
                                                 unsigned long size, unsigned long off)
{
  for (; off < size; off++)
    if (addr[off / BITS_PER_LONG] & (1UL << (off % BITS_PER_LONG)))
      return off;
  return size;
}
#define find_next_bit(addr, size, off) kshim_find_next_bit((addr), (size), (off))
#define find_first_bit(addr, size) kshim_find_next_bit((addr), (size), 0)
#define for_each_set_bit(bit, addr, size) \
  for ((bit) = kshim_find_next_bit((addr), (size), 0); (unsigned long)(bit) < (size); \
       (bit) = kshim_find_next_bit((addr), (size), (bit) + 1))
static inline bool test_bit (long nr, const volatile unsigned long * a)
{
  return (a[nr / BITS_PER_LONG] >> (nr % BITS_PER_LONG)) & 1;
}
static inline void set_bit (long nr, volatile unsigned long * a)
{
  a[nr / BITS_PER_LONG] |= 1UL << (nr % BITS_PER_LONG);
}
static inline void clear_bit (long nr, volatile unsigned long * a)
{
  a[nr / BITS_PER_LONG] &= ~(1UL << (nr % BITS_PER_LONG));
}
static inline bool test_and_set_bit (long nr, volatile unsigned long * a)
{
  bool old = test_bit (nr, a);
  set_bit (nr, a);
  return old;
}
static inline bool bitmap_empty (const unsigned long * src, unsigned int nbits)
{
  return kshim_find_next_bit (src, nbits, 0) >= nbits;
}
static inline bool bitmap_subset (const unsigned long * a, const unsigned long * b,
                                  unsigned int nbits)
{
  for (unsigned int i = 0; i < nbits; i++)
    if (test_bit (i, a) && !test_bit (i, b))
      return false;
  return true;
}

/* ---- allocation ---- */
#define GFP_KERNEL 0u
#define GFP_ATOMIC 0u
#define __GFP_ZERO 0x100u
#define kshim_default_gfp(...) GFP_KERNEL
static inline void * kmalloc (size_t n, gfp_t g) { return malloc (n); }
static inline void * kzalloc (size_t n, gfp_t g) { return calloc (1, n); }
static inline void * kcalloc (size_t n, size_t s, gfp_t g) { return calloc (n, s); }
static inline void * kmalloc_array (size_t n, size_t s, gfp_t g)
{
  size_t t;
  if (__builtin_mul_overflow (n, s, &t)) return NULL;
  return malloc (t);
}
static inline void * krealloc (const void * p, size_t n, gfp_t g)
{
  return realloc ((void *)p, n ? n : 1);
}
static inline void * krealloc_array (void * p, size_t n, size_t s, gfp_t g)
{
  size_t t;
  if (__builtin_mul_overflow (n, s, &t)) return NULL;
  return realloc (p, t ? t : 1);
}
static inline void kfree (const void * p) { free ((void *)p); }
static inline void kfree_const (const void * p) { free ((void *)p); }
static inline void kvfree (const void * p) { free ((void *)p); }
static inline void * kvmalloc (size_t n, gfp_t g) { return malloc (n); }
static inline void * kvzalloc (size_t n, gfp_t g) { return calloc (1, n); }
static inline char * kstrdup (const char * s, gfp_t g) { return s ? strdup (s) : NULL; }
static inline const char * kstrdup_const (const char * s, gfp_t g) { return kstrdup (s, g); }
static inline void * kmemdup (const void * s, size_t n, gfp_t g)
{
  void * p = malloc (n ? n : 1);
  if (p) memcpy (p, s, n);
  return p;
}
static inline __printf(2, 3) char * kasprintf (gfp_t g, const char * fmt, ...)
{
  va_list ap;
  char * s = NULL;
  va_start (ap, fmt);
  if (vasprintf (&s, fmt, ap) < 0) s = NULL;
  va_end (ap);
  return s;
}
#define kmalloc_obj(P, ...)    ((__typeof__(P) *)kmalloc(sizeof(__typeof__(P)), GFP_KERNEL))
#define kzalloc_obj(P, ...)    ((__typeof__(P) *)kzalloc(sizeof(__typeof__(P)), GFP_KERNEL))
#define kmalloc_objs(P, C, ...) \
  ((__typeof__(P) *)kmalloc(size_mul(sizeof(__typeof__(P)), (C)), GFP_KERNEL))
#define kzalloc_objs(P, C, ...) \
  ((__typeof__(P) *)kzalloc(size_mul(sizeof(__typeof__(P)), (C)), GFP_KERNEL))
#define kcalloc_objs(P, C, ...) kzalloc_objs(P, C)

/* ---- cleanup.h: guards are no-ops (single-threaded), __free runs ---- */
#define DEFINE_GUARD(...)
#define DEFINE_GUARD_COND(...)
#define DEFINE_LOCK_GUARD_0(...)
#define DEFINE_LOCK_GUARD_1(...)
#define DEFINE_CLASS(...)
#define guard(name) (void)
#define scoped_guard(name, ...) for (int __kshim_sg = 1; __kshim_sg; __kshim_sg = 0)
#define scoped_cond_guard(name, fail, ...) for (int __kshim_sg = 1; __kshim_sg; __kshim_sg = 0)
#define ACQUIRE(...)
#define ACQUIRE_ERR(...) 0
static inline void __kshim_free_kfree (void * p) { free (*(void **)p); }
#define __free(name) __attribute__((cleanup(__kshim_free_##name)))
#define DEFINE_FREE(...)
#define no_free_ptr(p) ({ __typeof__(p) __p = (p); (p) = NULL; __p; })
#define return_ptr(p) return no_free_ptr(p)

/* ---- sort.h (lib/sort.c is a heapsort; any correct sort gives the same
** result for the int keys sorted here) ---- */
typedef int (*cmp_func_t) (const void *, const void *);
typedef void (*swap_func_t) (void *, void *, int);
static inline void sort (void * base, size_t num, size_t size, cmp_func_t cmp, swap_func_t swp)
{
  (void)swp;
  if (num > 1) qsort (base, num, size, cmp);
}

/* ---- locks, refcounts ---- */
struct mutex { int locked; };
struct lock_class_key { int unused; };
typedef struct { int unused; } spinlock_t;
typedef struct { int unused; } wait_queue_head_t;
struct kref { int refcount; };
#define DEFINE_MUTEX(name) struct mutex name = { 0 }
#define mutex_init(m) ((void)(m))
#define mutex_init_with_key(m, k) ((void)(m), (void)(k))
#define mutex_destroy(m) ((void)(m))
#define mutex_lock(m) ((void)(m))
#define mutex_unlock(m) ((void)(m))
#define mutex_lock_interruptible(m) ((void)(m), 0)
#define lockdep_register_key(k) ((void)(k))
#define lockdep_unregister_key(k) ((void)(k))
#define spin_lock_init(l) ((void)(l))
#define init_waitqueue_head(q) ((void)(q))
#define wake_up_interruptible(q) ((void)(q))
#define kref_init(k) ((k)->refcount = 1)
#define kref_get(k) ((k)->refcount++)

/* ---- time ---- */
#ifndef CLOCK_REALTIME_ALARM
#define CLOCK_REALTIME_ALARM 8
#endif
#ifndef CLOCK_BOOTTIME_ALARM
#define CLOCK_BOOTTIME_ALARM 9
#endif
#ifndef CLOCK_SGI_CYCLE
#define CLOCK_SGI_CYCLE 10
#endif
#ifndef CLOCK_TAI
#define CLOCK_TAI 11
#endif
struct timespec64 { s64 tv_sec; long tv_nsec; };
static inline s64 ktime_get_real_ns (void) { return 0; }
static inline s64 ktime_get_ns (void) { return 0; }
static inline s64 ktime_get_raw_ns (void) { return 0; }
static inline s64 ktime_get_boottime_ns (void) { return 0; }
static inline s64 ktime_get_clocktai_ns (void) { return 0; }
static inline ktime_t ktime_get_coarse_real (void) { return 0; }
static inline s64 ktime_to_ns (ktime_t t) { return t; }
static inline void ktime_get_coarse_ts64 (struct timespec64 * ts) { ts->tv_sec = 0; ts->tv_nsec = 0; }
static inline s64 timespec64_to_ns (const struct timespec64 * ts)
{
  return ts->tv_sec * 1000000000LL + ts->tv_nsec;
}

/* ---- mm ---- */
#define PAGE_SIZE 4096UL
#define PAGE_MASK (~(PAGE_SIZE - 1))
#define offset_in_page(p) ((unsigned long)(p) & ~PAGE_MASK)
#define ARCH_DMA_MINALIGN 8
#define ARCH_KMALLOC_MINALIGN 8

/* ---- strings / printf ---- */
static inline int vscnprintf (char * buf, size_t size, const char * fmt, va_list ap)
{
  int i;
  if (size == 0) return 0;
  i = vsnprintf (buf, size, fmt, ap);
  if (i < 0) return 0;
  if ((size_t)i < size) return i;
  return (int)size - 1;
}
static inline __printf(3, 4) int scnprintf (char * buf, size_t size, const char * fmt, ...)
{
  va_list ap;
  int i;
  va_start (ap, fmt);
  i = vscnprintf (buf, size, fmt, ap);
  va_end (ap);
  return i;
}
/* fs/sysfs/file.c contract: buf is a page-aligned PAGE_SIZE buffer; a
** misaligned buf or an offset outside [0, PAGE_SIZE) is a kernel WARN and
** writes nothing. */
static inline __printf(3, 4) int sysfs_emit_at (char * buf, int at, const char * fmt, ...)
{
  va_list ap;
  int len;
  if (WARN (!buf || offset_in_page (buf) || at < 0 || at >= (int)PAGE_SIZE, "sysfs_emit_at"))
    return 0;
  va_start (ap, fmt);
  len = vscnprintf (buf + at, PAGE_SIZE - at, fmt, ap);
  va_end (ap);
  return len;
}
static inline __printf(2, 3) int sysfs_emit (char * buf, const char * fmt, ...)
{
  va_list ap;
  int len;
  if (WARN (!buf || offset_in_page (buf), "sysfs_emit"))
    return 0;
  va_start (ap, fmt);
  len = vscnprintf (buf, PAGE_SIZE, fmt, ap);
  va_end (ap);
  return len;
}
/* lib/string.c sysfs_streq / __sysfs_match_string contract: equal up to
** one trailing newline on either side; NULL entries are skipped... the
** kernel stops at the first NULL when n is -1, and skips it otherwise. */
static inline bool sysfs_streq (const char * s1, const char * s2)
{
  while (*s1 && *s1 == *s2) { s1++; s2++; }
  if (*s1 == *s2) return true;
  if (!*s1 && *s2 == '\n' && !s2[1]) return true;
  if (*s1 == '\n' && !s1[1] && !*s2) return true;
  return false;
}
static inline int __sysfs_match_string (const char * const * array, size_t n, const char * str)
{
  for (size_t i = 0; i < n; i++) {
    const char * item = array[i];
    if (!item) {
      if (n == (size_t)-1) break;
      continue;
    }
    if (sysfs_streq (item, str)) return (int)i;
  }
  return -EINVAL;
}
#define sysfs_match_string(a, s) __sysfs_match_string(a, ARRAY_SIZE(a), s)

/* lib/seq_buf.c contract: a write that does not fit (with its NUL) marks
** the buffer overflowed (len = size + 1) and adds nothing. */
struct seq_buf { char * buffer; size_t size; size_t len; };
static inline void seq_buf_init (struct seq_buf * s, char * buf, unsigned int size)
{
  s->buffer = buf; s->size = size; s->len = 0;
  if (size) buf[0] = '\0';
}
static inline bool seq_buf_has_overflowed (struct seq_buf * s) { return s->len > s->size; }
static inline __printf(2, 3) int seq_buf_printf (struct seq_buf * s, const char * fmt, ...)
{
  va_list ap;
  int len;
  if (s->len < s->size) {
    va_start (ap, fmt);
    len = vsnprintf (s->buffer + s->len, s->size - s->len, fmt, ap);
    va_end (ap);
    if (len >= 0 && s->len + len < s->size) {
      s->len += len;
      return 0;
    }
  }
  s->len = s->size + 1;
  return -1;
}

#undef _tolower
#define _tolower(c) ((unsigned char)(c) | 0x20)

/* ---- uaccess ---- */
static inline unsigned long copy_from_user (void * to, const void * from, unsigned long n)
{
  memcpy (to, from, n);
  return 0;
}
static inline unsigned long copy_to_user (void * to, const void * from, unsigned long n)
{
  memcpy (to, from, n);
  return 0;
}

/* ioctl numbers: <linux/ioctl.h> is the system uapi copy (not shimmed). */

/* ---- device model: inert ---- */
struct kobject { int unused; };
struct attribute { const char * name; umode_t mode; };
struct bin_attribute;
struct attribute_group {
  const char * name;
  umode_t (*is_visible) (struct kobject *, struct attribute *, int);
  umode_t (*is_bin_visible) (struct kobject *, const struct bin_attribute *, int);
  struct attribute ** attrs;
  const struct bin_attribute * const * bin_attrs;
};
struct device;
struct device_attribute {
  struct attribute attr;
  ssize_t (*show) (struct device * dev, struct device_attribute * attr, char * buf);
  ssize_t (*store) (struct device * dev, struct device_attribute * attr,
                    const char * buf, size_t count);
};
#define sysfs_attr_init(a) ((void)(a))
#ifndef S_IRUGO
#define S_IRUGO 0444
#endif
#define __ATTR(_name, _mode, _show, _store) \
  { .attr = { .name = #_name, .mode = (_mode) }, .show = (_show), .store = (_store) }
#define __ATTR_RO(_name) { .attr = { .name = #_name, .mode = 0444 }, .show = _name##_show }
#define __ATTR_WO(_name) { .attr = { .name = #_name, .mode = 0200 }, .store = _name##_store }
#define __ATTR_RW(_name) __ATTR(_name, 0644, _name##_show, _name##_store)
#define DEVICE_ATTR(_name, _mode, _show, _store) \
  struct device_attribute dev_attr_##_name = __ATTR(_name, _mode, _show, _store)
#define DEVICE_ATTR_RO(_name) struct device_attribute dev_attr_##_name = __ATTR_RO(_name)
#define DEVICE_ATTR_RW(_name) struct device_attribute dev_attr_##_name = __ATTR_RW(_name)
#define DEVICE_ATTR_WO(_name) struct device_attribute dev_attr_##_name = __ATTR_WO(_name)

struct bus_type { const char * name; };
struct device_type { const char * name; void (*release) (struct device * dev); };
struct fwnode_handle { int unused; };
struct device {
  struct device * parent;
  const struct device_type * type;
  const struct bus_type * bus;
  dev_t devt;
  const struct attribute_group ** groups;
  void * driver_data;
  struct fwnode_handle * fwnode;
  char * kshim_name;
};
static inline const char * dev_name (const struct device * d)
{
  return d->kshim_name ? d->kshim_name : "kshim-dev";
}
static inline __printf(2, 3) int dev_set_name (struct device * d, const char * fmt, ...)
{
  va_list ap;
  char * s = NULL;
  va_start (ap, fmt);
  if (vasprintf (&s, fmt, ap) < 0) s = NULL;
  va_end (ap);
  if (!s) return -ENOMEM;
  free (d->kshim_name);
  d->kshim_name = s;
  return 0;
}
static inline void device_initialize (struct device * d) { (void)d; }
static inline struct device * get_device (struct device * d) { return d; }
static inline void put_device (struct device * d) { (void)d; }
static inline void * dev_get_drvdata (const struct device * d) { return d->driver_data; }
static inline void dev_set_drvdata (struct device * d, void * p) { d->driver_data = p; }
static inline struct fwnode_handle * dev_fwnode (const struct device * d) { return d->fwnode; }
static inline void device_set_node (struct device * d, struct fwnode_handle * f) { d->fwnode = f; }
/* devm actions are not run: the tests release what they own. */
static inline int devm_add_action_or_reset (struct device * d, void (*fn) (void *), void * data)
{
  (void)d; (void)fn; (void)data;
  return 0;
}
static inline int device_property_read_string_array (const struct device * d, const char * p,
                                                     const char ** v, size_t n)
{
  return -EINVAL;
}
static inline int bus_register (const struct bus_type * b) { return 0; }
static inline void bus_unregister (const struct bus_type * b) { }
static inline struct device * bus_find_device_by_fwnode (const struct bus_type * b,
                                                         const struct fwnode_handle * f)
{
  return NULL;
}

/* property.h: no firmware description */
struct fwnode_reference_args {
  struct fwnode_handle * fwnode;
  unsigned int nargs;
  u64 args[8];
};
static inline int fwnode_property_read_string (const struct fwnode_handle * f, const char * p,
                                               const char ** v)
{
  return -EINVAL;
}
static inline int fwnode_property_get_reference_args (const struct fwnode_handle * f,
                                                      const char * prop, const char * nargs_prop,
                                                      unsigned int nargs, unsigned int index,
                                                      struct fwnode_reference_args * args)
{
  return -ENOENT;
}
static inline int fwnode_property_match_string (const struct fwnode_handle * f, const char * p,
                                                const char * s)
{
  return -EINVAL;
}
static inline bool fwnode_property_present (const struct fwnode_handle * f, const char * p)
{
  return false;
}
static inline void fwnode_handle_put (struct fwnode_handle * f) { }
#define fwnode_for_each_parent_node(fwnode, parent) \
  for ((parent) = NULL; (parent); (parent) = NULL)

/* chardev / fs / debugfs / ida */
struct cdev { struct module * owner; };
struct inode { struct cdev * i_cdev; };
struct file { void * private_data; };
struct poll_table_struct;
struct dentry;
struct file_operations {
  struct module * owner;
  loff_t (*llseek) (struct file *, loff_t, int);
  ssize_t (*read) (struct file *, char __user *, size_t, loff_t *);
  ssize_t (*write) (struct file *, const char __user *, size_t, loff_t *);
  __poll_t (*poll) (struct file *, struct poll_table_struct *);
  long (*unlocked_ioctl) (struct file *, unsigned int, unsigned long);
  long (*compat_ioctl) (struct file *, unsigned int, unsigned long);
  int (*open) (struct inode *, struct file *);
  int (*release) (struct inode *, struct file *);
};
static inline loff_t noop_llseek (struct file * f, loff_t o, int w) { return 0; }
static inline long compat_ptr_ioctl (struct file * f, unsigned int c, unsigned long a) { return 0; }
static inline int simple_open (struct inode * i, struct file * f) { return 0; }
static inline ssize_t simple_read_from_buffer (void __user * to, size_t count, loff_t * ppos,
                                               const void * from, size_t available)
{
  return 0;
}
static inline ssize_t simple_write_to_buffer (void * to, size_t available, loff_t * ppos,
                                              const void __user * from, size_t count)
{
  return 0;
}
static inline void cdev_init (struct cdev * c, const struct file_operations * f) { }
static inline int cdev_device_add (struct cdev * c, struct device * d) { return 0; }
static inline void cdev_device_del (struct cdev * c, struct device * d) { }
static inline int alloc_chrdev_region (dev_t * d, unsigned b, unsigned n, const char * name)
{
  *d = 0;
  return 0;
}
static inline void unregister_chrdev_region (dev_t d, unsigned n) { }
#define MINORBITS 20
#define MKDEV(ma, mi) (((ma) << MINORBITS) | (mi))
#define MAJOR(dev) ((unsigned int)((dev) >> MINORBITS))
#define MINOR(dev) ((unsigned int)((dev) & ((1U << MINORBITS) - 1)))
static inline struct dentry * debugfs_create_dir (const char * n, struct dentry * p) { return NULL; }
static inline struct dentry * debugfs_create_file (const char * n, umode_t m, struct dentry * p,
                                                   void * d, const struct file_operations * f)
{
  return NULL;
}
static inline void debugfs_remove (struct dentry * d) { }
static inline void debugfs_remove_recursive (struct dentry * d) { }
struct ida { int next; };
#define DEFINE_IDA(name) struct ida name = { 0 }
static inline int ida_alloc (struct ida * ida, gfp_t g) { return ida->next++; }
static inline void ida_free (struct ida * ida, unsigned int id) { }

#endif /* KSHIM_H */
