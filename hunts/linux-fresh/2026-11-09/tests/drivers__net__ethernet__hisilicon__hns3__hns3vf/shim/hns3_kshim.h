/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-in for the kernel headers that hns3's headers
** (hnae3.h, hclge_mbx.h, hns3_common/*.h, hns3vf/hclgevf_{main,cmd,trace}.h)
** and hns3vf/hclgevf_mbx.c pull in.  Every shim/linux/*.h, shim/net/*.h
** file includes this one.  Written from the kernel's documented semantics,
** not copied.  Little-endian host assumed (le*_to_cpu are identities). */
#ifndef HNS3_KSHIM_H
#define HNS3_KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef long long s64;
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef unsigned long long __le64;
typedef uint16_t __be16;
typedef uint32_t __be32;
typedef u64 dma_addr_t;
typedef unsigned int pci_ers_result_t;
typedef struct { int counter; } atomic_t;
typedef struct { int locked; } spinlock_t;
typedef struct { unsigned long bits[1]; } nodemask_t;

struct list_head { struct list_head *next, *prev; };
struct mutex { int locked; };
struct semaphore { int count; };
struct timer_list { int pending; };
struct work_struct { int pending; };
struct delayed_work { struct work_struct work; };
struct device { int id; };
struct pci_dev { struct device dev; };
struct net_device { char name[16]; };

/* only ever used through pointers by the hns3 headers */
struct sk_buff; struct seq_file; struct dentry; struct devlink;
struct pci_device_id; struct netlink_ext_ack; struct ifreq; struct ifla_vf_info;
struct ethtool_rxnfc; struct ethtool_rxfh_fields; struct ethtool_wolinfo;
struct ethtool_link_ksettings; struct ethtool_channels; struct ethtool_fec_stats;
struct kernel_ethtool_ts_info; struct kernel_hwtstamp_config;
struct ieee_pfc; struct ieee_ets; struct dcb_app;
struct flow_cls_offload; struct flow_keys; struct tc_mqprio_qopt_offload;

enum ethtool_phys_id_state {
  ETHTOOL_ID_INACTIVE, ETHTOOL_ID_ACTIVE, ETHTOOL_ID_ON, ETHTOOL_ID_OFF
};

/* ---- constants and helpers ---- */
#define __iomem
#define __always_unused
#define BITS_PER_LONG     64
#define BIT(nr)           (1UL << (nr))
#define GENMASK(h, l)     (((~0UL) << (l)) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define BITS_TO_LONGS(n)  (((n) + BITS_PER_LONG - 1) / BITS_PER_LONG)
#define DECLARE_BITMAP(name, bits) unsigned long name[BITS_TO_LONGS (bits)]
#define VLAN_N_VID        4096
#define ETH_ALEN          6
#define HZ                100
#define READ_ONCE(x)      (*(const volatile __typeof__ (x) *) &(x))
#define likely(x)         __builtin_expect (!!(x), 1)
#define unlikely(x)       __builtin_expect (!!(x), 0)
#define smp_rmb()         __sync_synchronize ()
#define smp_wmb()         __sync_synchronize ()
#define smp_mb()          __sync_synchronize ()

#define cpu_to_le16(x)    ((__le16) (u16) (x))
#define cpu_to_le32(x)    ((__le32) (u32) (x))
#define cpu_to_le64(x)    ((__le64) (u64) (x))
#define le16_to_cpu(x)    ((u16) (x))
#define le32_to_cpu(x)    ((u32) (x))
#define le64_to_cpu(x)    ((u64) (x))

/* ---- observation hooks (the tests read and reset these) ---- */
static int shim_dev_msgs;              /* dev_err / dev_warn / dev_info calls */
static int shim_usleeps;               /* usleep_range calls */
static int shim_mutex_locks;           /* mutex_lock calls */
static const volatile unsigned long *shim_setbit_watch;  /* word to watch */
static int shim_setbit_watch_oob;      /* set_bit(nr >= BITS_PER_LONG) on it */
static long shim_setbit_watch_last_nr;

static inline void shim_dev_log (const struct device *d, const char *fmt, ...)
{
  (void) d; (void) fmt;
  shim_dev_msgs++;
}
#define dev_err(d, ...)   shim_dev_log ((d), __VA_ARGS__)
#define dev_warn(d, ...)  shim_dev_log ((d), __VA_ARGS__)
#define dev_info(d, ...)  shim_dev_log ((d), __VA_ARGS__)
#define dev_dbg(d, ...)   shim_dev_log ((d), __VA_ARGS__)

static inline void usleep_range (unsigned long lo, unsigned long hi)
{
  (void) lo; (void) hi;
  shim_usleeps++;
}

static inline void mutex_lock (struct mutex *m)   { m->locked++; shim_mutex_locks++; }
static inline void mutex_unlock (struct mutex *m) { m->locked--; }
static inline void spin_lock (spinlock_t *l)      { l->locked++; }
static inline void spin_unlock (spinlock_t *l)    { l->locked--; }

/* Kernel bitops on unsigned long arrays (non-atomic here; single thread). */
static inline int test_bit (long nr, const volatile unsigned long *addr)
{
  return (int) ((addr[nr / BITS_PER_LONG] >> (nr % BITS_PER_LONG)) & 1UL);
}
static inline void set_bit (long nr, volatile unsigned long *addr)
{
  if (addr == shim_setbit_watch) {
    shim_setbit_watch_last_nr = nr;
    if (nr < 0 || nr >= BITS_PER_LONG)
      shim_setbit_watch_oob++;
  }
  addr[nr / BITS_PER_LONG] |= 1UL << (nr % BITS_PER_LONG);
}
static inline void clear_bit (long nr, volatile unsigned long *addr)
{
  addr[nr / BITS_PER_LONG] &= ~(1UL << (nr % BITS_PER_LONG));
}

static inline int  atomic_read (const atomic_t *v)  { return v->counter; }
static inline void atomic_set (atomic_t *v, int i)  { v->counter = i; }
static inline void atomic_inc (atomic_t *v)         { v->counter++; }
static inline void atomic_dec (atomic_t *v)         { v->counter--; }

static inline u32 readl (const volatile void *addr)
{
  return *(const volatile u32 *) addr;
}
#define readl_relaxed(a)  readl (a)
#define ARRAY_SIZE(a)     (sizeof (a) / sizeof ((a)[0]))

static inline void writel (u32 value, volatile void *addr)
{
  *(volatile u32 *) addr = value;
}

/* ---- tracepoints: every TRACE_EVENT / DEFINE_EVENT becomes an empty
** static inline trace_<name>(proto); DECLARE_EVENT_CLASS vanishes. ---- */
#define TP_PROTO(...)      __VA_ARGS__
#define TP_ARGS(...)       __VA_ARGS__
#define TRACE_EVENT(name, proto, ...) \
  static inline void trace_##name (proto) { }
#define DECLARE_EVENT_CLASS(name, ...)
#define DEFINE_EVENT(template, name, proto, ...) \
  static inline void trace_##name (proto) { }

#endif /* HNS3_KSHIM_H */
