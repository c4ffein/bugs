/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kshim.h — the minimum of the kernel's base vocabulary needed to compile
** a handful of stmmac .c files in userspace: fixed-width types, bit/field
** macros, endian helpers (identity: the test host is little-endian, like
** the kernel's le32 ABI), no-op locks and logging, and a fake MMIO layer.
**
** Fake MMIO: `void __iomem *` is plain memory (a buffer the test owns).
** readl/writel go straight to that memory and then call an optional hook,
** so a test can model a register's side effects (self-clearing busy bits,
** clear-on-read status, a free-running clock).  Each test is one
** translation unit, so the hooks are file-static. */

#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint8_t  __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef uint64_t __u64;
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef uint64_t __le64;
typedef uint16_t __be16;
typedef uint32_t __be32;
typedef u64      dma_addr_t;
typedef u64      phys_addr_t;
typedef s64      ktime_t;
typedef int      phy_interface_t;
typedef struct { int dummy; } spinlock_t;
typedef struct { int dummy; } rwlock_t;
typedef struct { int dummy; } wait_queue_head_t;
struct mutex { int dummy; };

/* Types only ever used through pointers. */
struct device;
struct device_node;
struct clk;
struct clk_bulk_data;
struct reset_control;
struct phylink_pcs;
struct phylink_config;
struct system_counterval_t;
struct sk_buff;
struct netlink_ext_ack;
struct ptp_clock;
struct ptp_clock_request;
struct ptp_system_timestamp;
struct platform_device;
struct net_device;
struct stmmac_priv;
struct mac_device_info;

#define __iomem
#define __percpu
#define __force
#define __rcu
#define __must_check
#define __always_inline inline
#define __maybe_unused __attribute__((unused))
#define ____cacheline_aligned
#define ____cacheline_aligned_in_smp
#define IS_ENABLED(x) 0
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)

#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)

#define BIT(n)      (1UL << (n))
#define BIT_ULL(n)  (1ULL << (n))
#define BIT_U32(n)  ((u32)BIT(n))
/* Same expression as the kernel's __GENMASK (include/uapi/linux/bits.h). */
#define GENMASK(h, l)     (((~0UL) << (l)) & (~0UL >> (63 - (h))))
#define GENMASK_ULL(h, l) (((~0ULL) << (l)) & (~0ULL >> (63 - (h))))
#define GENMASK_U32(h, l) ((u32)GENMASK(h, l))
#define U32_MAX ((u32)~0U)

#define __bf_shf(m) __builtin_ctzll(m)
#define FIELD_PREP(m, v) \
  ((__typeof__(m))((((__typeof__(m))(v)) << __bf_shf(m)) & (m)))
#define FIELD_GET(m, r) \
  ((__typeof__(m))(((r) & (m)) >> __bf_shf(m)))
#define FIELD_MAX(m) ((__typeof__(m))((m) >> __bf_shf(m)))

static inline u32 u32_encode_bits (u32 v, u32 field)
{
  return (v << __builtin_ctz (field)) & field;
}
static inline u32 u32_replace_bits (u32 old, u32 val, u32 field)
{
  return (old & ~field) | u32_encode_bits (val, field);
}

#define cpu_to_le16(x) ((u16)(x))
#define cpu_to_le32(x) ((u32)(x))
#define cpu_to_le64(x) ((u64)(x))
#define le16_to_cpu(x) ((u16)(x))
#define le32_to_cpu(x) ((u32)(x))
#define le64_to_cpu(x) ((u64)(x))
#define htons(x) ((u16)__builtin_bswap16 ((u16)(x)))
#define ntohs(x) ((u16)__builtin_bswap16 ((u16)(x)))

#define lower_32_bits(n) ((u32)((n) & 0xffffffff))
#define upper_32_bits(n) ((u32)(((u64)(n) >> 16) >> 16))

#define min(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a < _b ? _a : _b; })
#define max(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a > _b ? _a : _b; })
#define min_t(t, a, b) min ((t)(a), (t)(b))
#define max_t(t, a, b) max ((t)(a), (t)(b))

#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))
#define READ_ONCE(x)     (*(const volatile __typeof__(x) *)&(x))
#define WRITE_ONCE(x, v) (*(volatile __typeof__(x) *)&(x) = (v))

#define barrier()  __asm__ __volatile__("" ::: "memory")
#define dma_wmb()  barrier()
#define dma_rmb()  barrier()
#define wmb()      barrier()
#define rmb()      barrier()

#define NSEC_PER_SEC  1000000000L
#define NSEC_PER_USEC 1000L
#define USEC_PER_SEC  1000000L
#define PSEC_PER_NSEC 1000L

#define DIV_U64_ROUND_CLOSEST(x, d) ((u64)(((u64)(x) + ((d) / 2)) / (d)))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
static inline u64 div_u64 (u64 a, u32 b) { return a / b; }
static inline u64 div_u64_rem (u64 a, u32 b, u32 *rem) { *rem = (u32)(a % b); return a / b; }
static inline s64 div64_s64 (s64 a, s64 b) { return a / b; }
static inline u64 div64_u64 (u64 a, u64 b) { return a / b; }
#define do_div(n, base) ({ u32 __rem = (u32)((n) % (base)); (n) = (n) / (base); __rem; })
#define ilog2(n) ((n) ? 63 - __builtin_clzll ((u64)(n)) : -1)
#define __ffs(x) ((unsigned long)__builtin_ctzl ((unsigned long)(x)))

#define ETH_ALEN    6
#define ETH_HLEN    14
#define ETH_TLEN    2
#define ETH_FCS_LEN 4
#define ETH_P_8021Q  0x8100
#define ETH_P_8021AD 0x88A8

/* Logging: silent.  Arguments are not evaluated. */
#define pr_info(...)  do { } while (0)
#define pr_err(...)   do { } while (0)
#define pr_warn(...)  do { } while (0)
#define pr_debug(...) do { } while (0)
#define netdev_err(d, ...)  do { (void)(d); } while (0)
#define netdev_warn(d, ...) do { (void)(d); } while (0)
#define netdev_info(d, ...) do { (void)(d); } while (0)
#define netdev_dbg(d, ...)  do { (void)(d); } while (0)
#define dev_info(d, ...)    do { (void)(d); } while (0)
#define dev_err(d, ...)     do { (void)(d); } while (0)
#define dev_warn(d, ...)    do { (void)(d); } while (0)
#define net_ratelimit() 0
#define NL_SET_ERR_MSG_MOD(e, m)          do { (void)(e); } while (0)
#define NL_SET_ERR_MSG_FMT_MOD(e, ...)    do { (void)(e); } while (0)

/* Locks: no-ops (single-threaded tests). */
#define spin_lock_irqsave(l, f)        do { (void)(l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f)   do { (void)(l); (void)(f); } while (0)
#define read_lock_irqsave(l, f)        do { (void)(l); (f) = 0; } while (0)
#define read_unlock_irqrestore(l, f)   do { (void)(l); (void)(f); } while (0)
#define write_lock_irqsave(l, f)       do { (void)(l); (f) = 0; } while (0)
#define write_unlock_irqrestore(l, f)  do { (void)(l); (void)(f); } while (0)
#define mutex_lock(m)    do { (void)(m); } while (0)
#define mutex_unlock(m)  do { (void)(m); } while (0)
#define lockdep_assert_held(m) do { (void)(m); } while (0)
#define wake_up(q) do { (void)(q); } while (0)

/* ---- Fake MMIO ---- */
static void (*kshim_write_hook) (volatile void *addr, u32 val);
static u32  (*kshim_read_hook)  (const volatile void *addr, u32 val);
static unsigned long kshim_poll_timeouts;   /* polls that gave up */

static inline u32 readl (const volatile void *addr)
{
  u32 v = *(const volatile u32 *)addr;
  if (kshim_read_hook)
    v = kshim_read_hook (addr, v);
  return v;
}
static inline void writel (u32 val, volatile void *addr)
{
  *(volatile u32 *)addr = val;
  if (kshim_write_hook)
    kshim_write_hook (addr, val);
}
#define readl_relaxed(a)     readl (a)
#define writel_relaxed(v, a) writel ((v), (a))

/* Bounded poll: a register that never satisfies cond times out after a
** fixed number of reads (no sleeping).  Counted in kshim_poll_timeouts. */
#define KSHIM_POLL_TRIES 64
#define readl_poll_timeout(addr, val, cond, sleep_us, timeout_us) \
  ({ int __kp_ret = -ETIMEDOUT; \
     for (int __kp_i = 0; __kp_i < KSHIM_POLL_TRIES; __kp_i++) { \
       (val) = readl (addr); \
       if (cond) { __kp_ret = 0; break; } \
     } \
     if (__kp_ret) kshim_poll_timeouts++; \
     __kp_ret; })
#define readl_poll_timeout_atomic(addr, val, cond, d, t) \
  readl_poll_timeout (addr, val, cond, d, t)

/* ---- time ---- */
struct timespec64 { s64 tv_sec; long tv_nsec; };
static inline ktime_t timespec64_to_ktime (struct timespec64 ts)
{
  return ts.tv_sec * NSEC_PER_SEC + ts.tv_nsec;
}
static inline struct timespec64 ktime_to_timespec64 (ktime_t t)
{
  struct timespec64 ts;
  ts.tv_sec = t / NSEC_PER_SEC;
  ts.tv_nsec = t % NSEC_PER_SEC;
  if (ts.tv_nsec < 0) { ts.tv_sec--; ts.tv_nsec += NSEC_PER_SEC; }
  return ts;
}
#define ktime_after(a, b) ((a) > (b))
#define ktime_sub_ns(a, n) ((a) - (n))
#define ktime_add_ns(a, n) ((a) + (n))

#endif /* KSHIM_H */
