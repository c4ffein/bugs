/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* kshim.h — the minimum of the kernel API the leapraid driver's headers
** (leapraid.h, leapraid_func.h) and the functions our tests extract from
** its .c files need, for userspace.  Every <linux/...> / <scsi/...> header
** the driver includes is a one-line file in this directory that includes
** this one.
**
** Rules (BRIEF.md): kmalloc -> malloc (exact sizes, so ASan sees overruns),
** WARN_ON -> fails the test case (kshim_warn_fatal = 0 to only count),
** BUG_ON -> abort(), locks -> no-ops, EXPORT_SYMBOL -> nothing.
**
** SAS enum values below are the protocol constants (SAS standard / the
** kernel's include/scsi/sas.h API); struct layouts are our own stand-ins:
** only the fields the driver touches, in our own order. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <errno.h>

#include "hegel_c.h"

/* ---- types ---- */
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
typedef u16 __le16;
typedef u32 __le32;
typedef u64 __le64;
typedef u16 __be16;
typedef u32 __be32;
typedef u64 __be64;
typedef u64 dma_addr_t;
typedef unsigned int uint;
typedef unsigned short umode_t;
typedef unsigned int gfp_t;
typedef int irqreturn_t;
typedef int pci_ers_result_t;
typedef struct { int event; } pm_message_t;
typedef void *cpumask_var_t;

#define GFP_KERNEL 0u
#define GFP_ATOMIC 0u
#define GFP_NOWAIT 0u

#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif

/* ---- attributes ---- */
#define __packed            __attribute__((__packed__))
#define __aligned(x)        __attribute__((__aligned__(x)))
#define __iomem
#define __user
#define __force
#define __init
#define __exit
#define __must_check
#define noinline            __attribute__((__noinline__))
#define __always_inline     inline __attribute__((__always_inline__))
#define likely(x)           __builtin_expect(!!(x), 1)
#define unlikely(x)         __builtin_expect(!!(x), 0)
#define fallthrough         __attribute__((__fallthrough__))
#define READ_ONCE(x)        (*(volatile __typeof__(x) *)&(x))
#define WRITE_ONCE(x, v)    (*(volatile __typeof__(x) *)&(x) = (v))
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define MODULE_LICENSE(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_VERSION(x)
#define MODULE_PARM_DESC(a, b)
#define module_param(a, b, c)

/* ---- arithmetic helpers ---- */
#define ARRAY_SIZE(a)       (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof (type, member)))
#define min(a, b)           ((a) < (b) ? (a) : (b))
#define max(a, b)           ((a) > (b) ? (a) : (b))
#define min_t(t, a, b)      ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define max_t(t, a, b)      ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define upper_32_bits(n)    ((u32)(((u64)(n)) >> 32))
#define lower_32_bits(n)    ((u32)((u64)(n) & 0xffffffffu))
#define BIT(n)              (1UL << (n))
#define DIV_ROUND_UP(n, d)  (((n) + (d) - 1) / (d))

/* ---- endianness (x86-64: little endian) ---- */
#define cpu_to_le16(x)      ((u16)(x))
#define cpu_to_le32(x)      ((u32)(x))
#define cpu_to_le64(x)      ((u64)(x))
#define le16_to_cpu(x)      ((u16)(x))
#define le32_to_cpu(x)      ((u32)(x))
#define le64_to_cpu(x)      ((u64)(x))
#define cpu_to_be16(x)      __builtin_bswap16 ((u16)(x))
#define cpu_to_be32(x)      __builtin_bswap32 ((u32)(x))
#define cpu_to_be64(x)      __builtin_bswap64 ((u64)(x))
#define be16_to_cpu(x)      __builtin_bswap16 ((u16)(x))
#define be32_to_cpu(x)      __builtin_bswap32 ((u32)(x))
#define be64_to_cpu(x)      __builtin_bswap64 ((u64)(x))

/* ---- WARN / BUG ---- */
static int kshim_warn_fatal = 1;     /* a WARN fails the case */
static int kshim_warn_count = 0;

static inline void kshim_warn (const char * file, int line, const char * what)
{
  kshim_warn_count++;
  if (kshim_warn_fatal) {
    static char origin[256], msg[512];
    snprintf (origin, sizeof origin, "WARN_ON at %s:%d", file, line);
    snprintf (msg, sizeof msg, "kernel WARN_ON(%s) fired at %s:%d", what, file, line);
    hegel_fail_with_origin (origin, msg);
  }
}

#define WARN_ON(c) ({ int kshim_c_ = !!(c); \
                      if (kshim_c_) kshim_warn (__FILE__, __LINE__, #c); kshim_c_; })
#define WARN_ON_ONCE(c)     WARN_ON (c)
#define WARN(c, ...)        WARN_ON (c)
#define WARN_ONCE(c, ...)   WARN_ON (c)
#define BUG_ON(c)           do { if (c) abort (); } while (0)
#define BUG()               abort ()

/* ---- logging: formatted into a scratch buffer (so a bad %s argument
** still crashes, as it would in printk), then dropped. ---- */
static int kshim_log_count = 0;

static inline void kshim_log (const void * dev, const char * fmt, ...)
{
  char buf[1024];
  va_list ap;
  (void) dev;
  va_start (ap, fmt);
  vsnprintf (buf, sizeof buf, fmt, ap);
  va_end (ap);
  kshim_log_count++;
}

#define dev_err(d, ...)     kshim_log ((d), __VA_ARGS__)
#define dev_warn(d, ...)    kshim_log ((d), __VA_ARGS__)
#define dev_info(d, ...)    kshim_log ((d), __VA_ARGS__)
#define dev_notice(d, ...)  kshim_log ((d), __VA_ARGS__)
#define dev_dbg(d, ...)     kshim_log ((d), __VA_ARGS__)
#define dev_printk(l, d, ...) kshim_log ((d), __VA_ARGS__)
#define pr_err(...)         kshim_log (NULL, __VA_ARGS__)
#define pr_warn(...)        kshim_log (NULL, __VA_ARGS__)
#define pr_info(...)        kshim_log (NULL, __VA_ARGS__)
#define pr_debug(...)       kshim_log (NULL, __VA_ARGS__)
#define sdev_printk(l, s, ...)    kshim_log ((s), __VA_ARGS__)
#define starget_printk(l, s, ...) kshim_log ((s), __VA_ARGS__)
#define scmd_printk(l, s, ...)    kshim_log ((s), __VA_ARGS__)
#define KERN_ERR     ""
#define KERN_WARNING ""
#define KERN_INFO    ""
#define KERN_DEBUG   ""

/* ---- memory: exact-size malloc, optional fail-at-N ---- */
static long kshim_alloc_count = 0;
static long kshim_alloc_fail_at = -1;      /* the N-th allocation (0-based) fails */

static inline int kshim_alloc_fails (void)
{
  return kshim_alloc_count++ == kshim_alloc_fail_at;
}

static inline void * kmalloc (size_t sz, gfp_t g)
{ (void) g; return kshim_alloc_fails () ? NULL : malloc (sz); }
static inline void * kzalloc (size_t sz, gfp_t g)
{ (void) g; return kshim_alloc_fails () ? NULL : calloc (1, sz); }
static inline void * kcalloc (size_t n, size_t sz, gfp_t g)
{ (void) g; return kshim_alloc_fails () ? NULL : calloc (n, sz); }
static inline void * kmalloc_array (size_t n, size_t sz, gfp_t g)
{ (void) g; return kshim_alloc_fails () ? NULL : calloc (n, sz); }
static inline void kfree (const void * p) { free ((void *) p); }

struct device { void * driver_data; int kshim_id; };

static inline void * dma_alloc_coherent (struct device * d, size_t sz, dma_addr_t * dma,
                                         gfp_t g)
{
  void * p;
  (void) d; (void) g;
  if (kshim_alloc_fails ()) return NULL;
  p = calloc (1, sz);
  *dma = (dma_addr_t)(uintptr_t) p;
  return p;
}
static inline void dma_free_coherent (struct device * d, size_t sz, void * p, dma_addr_t dma)
{ (void) d; (void) sz; (void) dma; free (p); }

/* ---- MMIO ---- */
static inline u32 readl (const volatile void * a) { return *(const volatile u32 *) a; }
static inline void writel (u32 v, volatile void * a) { *(volatile u32 *) a = v; }
static inline u64 readq (const volatile void * a) { return *(const volatile u64 *) a; }
static inline void writeq (u64 v, volatile void * a) { *(volatile u64 *) a = v; }

/* ---- time ---- */
#define HZ 100
static unsigned long kshim_jiffies = 0;
#define jiffies kshim_jiffies
#define udelay(x)             ((void) 0)
#define mdelay(x)             ((void) 0)
#define msleep(x)             ((void) 0)
#define ssleep(x)             ((void) 0)
#define usleep_range(a, b)    ((void) 0)
#define cond_resched()        ((void) 0)
#define raw_smp_processor_id() 0
#define smp_processor_id()    0

/* ---- lists ---- */
struct list_head { struct list_head * next, * prev; };
#define LIST_HEAD_INIT(n) { &(n), &(n) }
#define LIST_HEAD(n) struct list_head n = LIST_HEAD_INIT (n)
static inline void INIT_LIST_HEAD (struct list_head * l) { l->next = l; l->prev = l; }
static inline void kshim_list_add (struct list_head * n, struct list_head * p,
                                   struct list_head * nx)
{ nx->prev = n; n->next = nx; n->prev = p; p->next = n; }
static inline void list_add (struct list_head * n, struct list_head * h)
{ kshim_list_add (n, h, h->next); }
static inline void list_add_tail (struct list_head * n, struct list_head * h)
{ kshim_list_add (n, h->prev, h); }
static inline void list_del (struct list_head * e)
{
  e->prev->next = e->next; e->next->prev = e->prev;
  e->next = (struct list_head *) 0x100; e->prev = (struct list_head *) 0x122;  /* poison */
}
static inline void list_del_init (struct list_head * e)
{ e->prev->next = e->next; e->next->prev = e->prev; INIT_LIST_HEAD (e); }
static inline int list_empty (const struct list_head * h) { return h->next == h; }
static inline void list_move_tail (struct list_head * e, struct list_head * h)
{ e->prev->next = e->next; e->next->prev = e->prev; list_add_tail (e, h); }
#define list_entry(p, t, m)        container_of (p, t, m)
#define list_first_entry(h, t, m)  list_entry ((h)->next, t, m)
#define list_first_entry_or_null(h, t, m) \
  (list_empty (h) ? NULL : list_first_entry (h, t, m))
#define list_next_entry(p, m)      list_entry ((p)->m.next, __typeof__(*(p)), m)
#define list_for_each_entry(p, h, m) \
  for (p = list_entry ((h)->next, __typeof__(*p), m); &p->m != (h); \
       p = list_entry (p->m.next, __typeof__(*p), m))
#define list_for_each_entry_safe(p, n, h, m) \
  for (p = list_entry ((h)->next, __typeof__(*p), m), \
       n = list_entry (p->m.next, __typeof__(*p), m); &p->m != (h); \
       p = n, n = list_entry (n->m.next, __typeof__(*n), m))

/* ---- locks, completions, waitqueues, atomics (single threaded) ---- */
typedef struct { int kshim_locked; } spinlock_t;
struct mutex { int kshim_locked; };
struct completion { int done; };
typedef struct { int kshim_dummy; } wait_queue_head_t;
typedef struct { int counter; } atomic_t;
#define ATOMIC_INIT(v) { (v) }
#define DEFINE_SPINLOCK(n) spinlock_t n = { 0 }
#define spin_lock_init(l)              ((void)(l))
#define spin_lock(l)                   ((void)(l))
#define spin_unlock(l)                 ((void)(l))
#define spin_lock_irq(l)               ((void)(l))
#define spin_unlock_irq(l)             ((void)(l))
#define spin_lock_irqsave(l, f)        ((void)(l), (f) = 0)
#define spin_unlock_irqrestore(l, f)   ((void)(l), (void)(f))
#define lockdep_assert_held(l)         ((void)(l))
#define mutex_init(m)                  ((void)(m))
#define mutex_lock(m)                  ((void)(m))
#define mutex_unlock(m)                ((void)(m))
#define mutex_trylock(m)               ((void)(m), 1)
#define init_completion(c)             ((c)->done = 0)
#define complete(c)                    ((c)->done = 1)
#define wait_for_completion_timeout(c, t) ((c)->done ? 1UL : 0UL)
#define init_waitqueue_head(w)         ((void)(w))
#define wake_up(w)                     ((void)(w))
#define wake_up_all(w)                 ((void)(w))
static inline int  atomic_read (const atomic_t * a) { return a->counter; }
static inline void atomic_set (atomic_t * a, int v) { a->counter = v; }
static inline void atomic_inc (atomic_t * a) { a->counter++; }
static inline void atomic_dec (atomic_t * a) { a->counter--; }
static inline int  atomic_inc_return (atomic_t * a) { return ++a->counter; }
static inline int  atomic_dec_return (atomic_t * a) { return --a->counter; }
static inline int  atomic_dec_and_test (atomic_t * a) { return --a->counter == 0; }

/* ---- kref ---- */
struct kref { atomic_t refcount; };
static inline void kref_init (struct kref * k) { k->refcount.counter = 1; }
static inline unsigned int kref_read (const struct kref * k) { return k->refcount.counter; }
static inline void kref_get (struct kref * k)
{
  WARN_ON (k->refcount.counter <= 0);           /* get on a dead object */
  k->refcount.counter++;
}
static inline int kref_put (struct kref * k, void (*release) (struct kref *))
{
  WARN_ON (k->refcount.counter <= 0);           /* put below zero */
  if (--k->refcount.counter == 0) { release (k); return 1; }
  return 0;
}

/* ---- work ---- */
struct work_struct { int kshim_dummy; };
struct delayed_work { struct work_struct work; };
struct workqueue_struct;
struct task_struct;
struct dma_pool;
struct inode;
struct file;
struct vm_area_struct;
struct kobject;
struct bsg_job;
struct bsg_buffer;
struct sas_function_template;
struct scsi_transport_template;
struct pci_device_id;

/* ---- PCI ---- */
struct pci_bus { int number; };
struct pci_dev {
  struct device    dev;
  struct pci_bus * bus;
  unsigned int     devfn;
  u16              vendor, device, subsystem_vendor, subsystem_device;
  u8               revision;
};
#define PCI_VENDOR_ID 0x00

/* ---- scatterlist ---- */
struct scatterlist {
  dma_addr_t   dma_address;
  unsigned int dma_length;
  unsigned int length;
  int          kshim_last;                  /* sg_next returns NULL after this one */
};
#define sg_dma_address(sg)  ((sg)->dma_address)
#define sg_dma_len(sg)      ((sg)->dma_length)
static inline struct scatterlist * sg_next (struct scatterlist * sg)
{ return sg->kshim_last ? NULL : sg + 1; }
#define SG_CHUNK_SIZE 128

/* ---- block / SCSI midlayer ---- */
enum dma_data_direction { DMA_BIDIRECTIONAL = 0, DMA_TO_DEVICE = 1, DMA_FROM_DEVICE = 2,
                          DMA_NONE = 3 };

struct request { u32 tag; u16 ioprio; };
struct blk_mq_tag_set { int nr_maps; };
struct scsi_lun { u8 scsi_lun[8]; };

#define SCSI_SENSE_BUFFERSIZE 96

enum scsi_host_state {
  SHOST_CREATED = 1, SHOST_RUNNING, SHOST_CANCEL, SHOST_DEL, SHOST_RECOVERY,
  SHOST_CANCEL_RECOVERY, SHOST_DEL_RECOVERY,
};

enum scsi_qc_status {
  SCSI_MLQUEUE_HOST_BUSY = 0x1055, SCSI_MLQUEUE_DEVICE_BUSY = 0x1056,
  SCSI_MLQUEUE_EH_RETRY = 0x1057, SCSI_MLQUEUE_TARGET_BUSY = 0x1058,
};

struct Scsi_Host {
  int                    can_queue;
  unsigned int           nr_hw_queues;
  unsigned short         sg_tablesize;
  unsigned int           host_tagset;
  unsigned int           nr_maps;
  void *                 hostdata;         /* shost_priv() */
  unsigned int           unique_id;
  struct scsi_transport_template * transportt;
  unsigned int           tmf_in_progress;
  unsigned int           max_sectors;
  u64                    max_lun;
  unsigned int           max_id;
  unsigned short         max_cmd_len;
  struct device          shost_gendev;
  struct blk_mq_tag_set  tag_set;
  enum scsi_host_state   shost_state;
};

struct scsi_target {
  void *        hostdata;
  unsigned int  channel;
  unsigned int  id;
  struct device dev;
};

struct scsi_device {
  struct Scsi_Host *   host;
  void *               hostdata;
  u64                  lun;
  unsigned int         channel;
  unsigned int         id;
  int                  queue_depth;
  unsigned int         tagged_supported;
  unsigned int         no_uld_attach;
  struct scsi_target * sdev_target;
  struct device        sdev_gendev;
};

struct scsi_cmnd {
  struct scsi_device *    device;
  int                     result;
  u8 *                    cmnd;
  unsigned short          cmd_len;
  u8 *                    sense_buffer;
  unsigned int            underflow;
  enum dma_data_direction sc_data_direction;
  unsigned long           jiffies_at_alloc;
  /* stand-ins for the midlayer's sg table / private area / request */
  struct scatterlist *    kshim_sgl;
  int                     kshim_nents;     /* what scsi_dma_map returns */
  unsigned int            kshim_bufflen;
  void *                  kshim_priv;      /* scsi_cmd_priv() */
  struct request          kshim_rq;
};

#define scsi_sglist(c)      ((c)->kshim_sgl)
#define scsi_dma_map(c)     ((c)->kshim_nents)
#define scsi_dma_unmap(c)   ((void)(c))
#define scsi_bufflen(c)     ((c)->kshim_bufflen)
#define scsi_cmd_priv(c)    ((c)->kshim_priv)
#define scsi_cmd_to_rq(c)   (&(c)->kshim_rq)
#define shost_priv(h)       ((h)->hostdata)
#define scsi_get_host_state(h) ((h)->shost_state)

/* ---- SAS transport ---- */
enum sas_device_type {
  SAS_PHY_UNUSED = 0, SAS_END_DEVICE = 1, SAS_EDGE_EXPANDER_DEVICE = 2,
  SAS_FANOUT_EXPANDER_DEVICE = 3, SAS_HA = 4, SAS_SATA_DEV = 5, SAS_SATA_PM = 7,
  SAS_SATA_PM_PORT = 8, SAS_SATA_PENDING = 9,
};
enum sas_protocol {
  SAS_PROTOCOL_NONE = 0, SAS_PROTOCOL_SATA = 0x01, SAS_PROTOCOL_SMP = 0x02,
  SAS_PROTOCOL_STP = 0x04, SAS_PROTOCOL_SSP = 0x08, SAS_PROTOCOL_ALL = 0x0E,
  SAS_PROTOCOL_STP_ALL = 0x05, SAS_PROTOCOL_INTERNAL_ABORT = 0x10,
};
enum sas_linkrate {
  SAS_LINK_RATE_UNKNOWN = 0, SAS_PHY_DISABLED = 1, SAS_PHY_RESET_PROBLEM = 2,
  SAS_SATA_SPINUP_HOLD = 3, SAS_SATA_PORT_SELECTOR = 4, SAS_PHY_RESET_IN_PROGRESS = 5,
  SAS_LINK_RATE_1_5_GBPS = 8, SAS_LINK_RATE_G1 = 8, SAS_LINK_RATE_3_0_GBPS = 9,
  SAS_LINK_RATE_G2 = 9, SAS_LINK_RATE_6_0_GBPS = 10, SAS_LINK_RATE_12_0_GBPS = 11,
  SAS_LINK_RATE_22_5_GBPS = 12, SAS_LINK_RATE_FAILED = 0x10, SAS_PHY_VIRTUAL = 0x11,
};
struct sas_identify {
  enum sas_device_type device_type;
  enum sas_protocol    initiator_port_protocols;
  enum sas_protocol    target_port_protocols;
  u64                  sas_address;
  u8                   phy_identifier;
};
struct sas_rphy;
struct sas_phy;
struct sas_port;
#define SAS_EXPANDER_VENDOR_ID_LEN            8
#define SAS_EXPANDER_PRODUCT_ID_LEN           16
#define SAS_EXPANDER_PRODUCT_REV_LEN          4
#define SAS_EXPANDER_COMPONENT_VENDOR_ID_LEN  8
#define SMP_PHY_CONTROL                       0x91

/* Sub-agents add what their own tests need in their own header
** (shim/kshim_<id>.h), included by their tests after this one. */

#endif /* KSHIM_H */
