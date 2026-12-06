/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* kshim.h — the userspace kernel stand-ins drivers/crypto/intel/iaa needs.
**
** Every <linux/...> header the driver includes is a one-line file that
** includes this one.  Written for one translation unit per test (everything
** is static).  Semantics follow the kernel where the driver depends on them:
**   - list_del poisons, and a second list_del of the same entry is reported
**     (what CONFIG_DEBUG_LIST does) as a test failure;
**   - mutexes / spinlocks detect recursive lock and unlock-while-unlocked;
**   - WARN_ON / BUG_ON fail the test;
**   - kzalloc & co, dma_alloc_coherent, alloc_percpu, mempool_alloc can be
**     made to fail at the N-th call (kshim_fail_at), with live counters;
**   - the DMA API keeps a ledger: double map, unmap of an unmapped entry,
**     and direction / size mismatches (what CONFIG_DMA_API_DEBUG checks)
**     fail the test;
**   - crypto_register_acomp refuses an algorithm that is already
**     registered with -EEXIST, as crypto/algapi.c's __crypto_register_alg.
*/
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <sys/types.h>

#include "hegel_c.h"
#include "linux/types.h"

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef long long s64;
typedef u64 dma_addr_t;
typedef unsigned int gfp_t;
typedef struct { long long counter; } atomic64_t;
typedef struct { int counter; } atomic_t;

/* ---- attributes / misc macros ---- */
#define __packed        __attribute__((packed))
#define __percpu
#define __init
#define __exit
#define __must_check
#define likely(x)       __builtin_expect (!!(x), 1)
#define unlikely(x)     __builtin_expect (!!(x), 0)
#define BIT(n)          (1UL << (n))
#define GFP_KERNEL      0u
#define GFP_ATOMIC      1u
#define PAGE_SIZE       4096UL
#define CRYPTO_MINALIGN_ATTR __attribute__((aligned(16)))
#define cpu_relax()     do { } while (0)

#define KSHIM_DECL               extern int kshim_unused_decl
#define EXPORT_SYMBOL(x)         KSHIM_DECL
#define EXPORT_SYMBOL_GPL(x)     KSHIM_DECL
#define MODULE_LICENSE(x)        KSHIM_DECL
#define MODULE_AUTHOR(x)         KSHIM_DECL
#define MODULE_DESCRIPTION(x)    KSHIM_DECL
#define MODULE_IMPORT_NS(x)      KSHIM_DECL
#define MODULE_ALIAS(x)          KSHIM_DECL
#define module_init(x)           KSHIM_DECL
#define module_exit(x)           KSHIM_DECL

struct module { int unused; };
#define THIS_MODULE ((struct module *) 0)
static inline bool try_module_get (struct module *m) { (void) m; return true; }
static inline void module_put (struct module *m) { (void) m; }

#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

/* ---- failures ---- */
static inline void kshim_fail (const char *origin, const char *what)
{
  hegel_fail_with_origin (origin, what);
}

#define KSHIM__STR2(x) #x
#define KSHIM__STR(x) KSHIM__STR2(x)
#define WARN_ON(cond) ({ \
  int __kw = !!(cond); \
  if (__kw) kshim_fail ("WARN_ON at " __FILE__ ":" KSHIM__STR(__LINE__), \
                        "WARN_ON(" #cond ") fired"); \
  __kw; })
#define WARN_ON_ONCE(cond) WARN_ON (cond)
#define BUG_ON(cond) do { if (cond) kshim_fail ("BUG_ON at " __FILE__ ":" \
                          KSHIM__STR(__LINE__), "BUG_ON(" #cond ")"); } while (0)

/* ---- printk: compiled (so the arguments type-check) but silent ---- */
#define KERN_INFO "6"
#define DUMP_PREFIX_OFFSET 1
#define pr_debug(fmt, ...) do { if (0) fprintf (stderr, fmt, ##__VA_ARGS__); } while (0)
#define pr_info(fmt, ...)  do { if (0) fprintf (stderr, fmt, ##__VA_ARGS__); } while (0)
#define pr_warn(fmt, ...)  do { if (0) fprintf (stderr, fmt, ##__VA_ARGS__); } while (0)
#define pr_err(fmt, ...)   do { if (0) fprintf (stderr, fmt, ##__VA_ARGS__); } while (0)
#define dev_dbg(d, fmt, ...) \
  do { (void) (d); if (0) fprintf (stderr, fmt, ##__VA_ARGS__); } while (0)
#define dev_err(d, fmt, ...) \
  do { (void) (d); if (0) fprintf (stderr, fmt, ##__VA_ARGS__); } while (0)

static inline void print_hex_dump (const char *level, const char *prefix, int type,
                                   int rowsize, int groupsize, const void *buf,
                                   size_t len, bool ascii)
{
  /* read what the kernel would print, so ASan sees an over-read */
  volatile unsigned char sink = 0;
  size_t i;
  (void) level; (void) prefix; (void) type; (void) rowsize; (void) groupsize;
  (void) ascii;
  for (i = 0; i < len; i++)
    sink ^= ((const unsigned char *) buf)[i];
  (void) sink;
}

/* ---- error pointers ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void *ptr) { return (long) ptr; }
static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long) ptr >= (unsigned long) -MAX_ERRNO;
}

/* ---- lists (kernel semantics, including poisoning) ---- */
struct list_head { struct list_head *next, *prev; };
#define LIST_HEAD_INIT(name) { &(name), &(name) }
#define LIST_HEAD(name) struct list_head name = LIST_HEAD_INIT (name)
#define KSHIM_LIST_POISON1 ((struct list_head *) (uintptr_t) 0x100)
#define KSHIM_LIST_POISON2 ((struct list_head *) (uintptr_t) 0x122)

static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline bool list_empty (const struct list_head *h) { return h->next == h; }
static inline void list_add_tail (struct list_head *n, struct list_head *h)
{
  struct list_head *p = h->prev;
  n->next = h;
  n->prev = p;
  p->next = n;
  h->prev = n;
}
static inline void list_add (struct list_head *n, struct list_head *h)
{
  struct list_head *nx = h->next;
  n->next = nx;
  n->prev = h;
  nx->prev = n;
  h->next = n;
}
static inline void list_del (struct list_head *e)
{
  if (e->next == KSHIM_LIST_POISON1 || e->prev == KSHIM_LIST_POISON2) {
    kshim_fail ("list_del of a deleted entry",
                "list_del: entry already deleted (CONFIG_DEBUG_LIST would report "
                "list corruption; without it this dereferences LIST_POISON)");
    return;
  }
  if (e->next->prev != e || e->prev->next != e) {
    kshim_fail ("list_del of a corrupted entry", "list_del: neighbours do not point back");
    return;
  }
  e->next->prev = e->prev;
  e->prev->next = e->next;
  e->next = KSHIM_LIST_POISON1;
  e->prev = KSHIM_LIST_POISON2;
}
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_first_entry(head, type, member) list_entry ((head)->next, type, member)
#define list_first_entry_or_null(head, type, member) \
  (list_empty (head) ? NULL : list_first_entry (head, type, member))
#define list_for_each_entry(pos, head, member) \
  for (pos = list_entry ((head)->next, __typeof__ (*pos), member); \
       &pos->member != (head); \
       pos = list_entry (pos->member.next, __typeof__ (*pos), member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_entry ((head)->next, __typeof__ (*pos), member), \
       n = list_entry (pos->member.next, __typeof__ (*pos), member); \
       &pos->member != (head); \
       pos = n, n = list_entry (n->member.next, __typeof__ (*n), member))

/* ---- locks: no concurrency, but imbalance is a failure ---- */
struct mutex { int locked; };
#define DEFINE_MUTEX(name) struct mutex name = { 0 }
static inline void mutex_init (struct mutex *m) { m->locked = 0; }
static inline void mutex_lock (struct mutex *m)
{
  if (m->locked)
    kshim_fail ("mutex_lock recursion", "mutex_lock on a mutex already held (deadlock)");
  m->locked = 1;
}
static inline void mutex_unlock (struct mutex *m)
{
  if (!m->locked)
    kshim_fail ("mutex_unlock unlocked", "mutex_unlock of a mutex not held");
  m->locked = 0;
}
typedef struct { int locked; } spinlock_t;
static inline void spin_lock_init (spinlock_t *l) { l->locked = 0; }
static inline void spin_lock (spinlock_t *l)
{
  if (l->locked)
    kshim_fail ("spin_lock recursion", "spin_lock on a lock already held (deadlock)");
  l->locked = 1;
}
static inline void spin_unlock (spinlock_t *l)
{
  if (!l->locked)
    kshim_fail ("spin_unlock unlocked", "spin_unlock of a lock not held");
  l->locked = 0;
}

/* ---- allocation, with fault injection and live counters ---- */
static int  kshim_fail_at = -1;     /* N >= 0: the N-th failable call fails */
static long kshim_failable_calls;   /* failable calls made so far */
static long kshim_live_allocs;      /* kzalloc & co minus kfree */
static long kshim_live_coherent;    /* dma_alloc_coherent minus dma_free_coherent */

static inline bool kshim_should_fail (void)
{
  long n = kshim_failable_calls++;
  return kshim_fail_at >= 0 && n == kshim_fail_at;
}
static inline void *kzalloc (size_t size, gfp_t gfp)
{
  void *p;
  (void) gfp;
  if (kshim_should_fail ())
    return NULL;
  p = calloc (1, size ? size : 1);
  if (p)
    kshim_live_allocs++;
  return p;
}
static inline void *kmalloc (size_t size, gfp_t gfp)
{
  return kzalloc (size, gfp);
}
static inline void kfree (const void *p)
{
  if (!p)
    return;
  kshim_live_allocs--;
  free ((void *) p);
}
static inline char *kstrdup (const char *s, gfp_t gfp)
{
  size_t n;
  char *p;
  if (!s)
    return NULL;
  n = strlen (s) + 1;
  p = kmalloc (n, gfp);
  if (p)
    memcpy (p, s, n);
  return p;
}
static inline void *kmemdup (const void *src, size_t len, gfp_t gfp)
{
  void *p = kmalloc (len, gfp);
  if (p)
    memcpy (p, src, len);
  return p;
}
#define kzalloc_obj(P, ...) ((__typeof__ (P) *) kzalloc (sizeof (P), GFP_KERNEL))
#define kzalloc_objs(P, COUNT, ...) \
  ((__typeof__ (P) *) kzalloc (sizeof (P) * (size_t) (COUNT), GFP_KERNEL))

/* ---- topology: possible cpus 0..n-1 (x86), each on one online node ---- */
#define KSHIM_MAX_CPUS  64
#define KSHIM_MAX_NODES 8
struct cpumask { uint64_t bits; };
static int kshim_nr_possible = 1;
static int kshim_nr_online_nodes = 1;
static int kshim_cpu_node[KSHIM_MAX_CPUS];
static struct cpumask kshim_node_mask[KSHIM_MAX_NODES];
static int kshim_current_cpu;

/* Rebuild the node masks from kshim_cpu_node[]. */
static inline void kshim_topology_build (void)
{
  int c, n;
  for (n = 0; n < KSHIM_MAX_NODES; n++)
    kshim_node_mask[n].bits = 0;
  for (c = 0; c < kshim_nr_possible; c++)
    kshim_node_mask[kshim_cpu_node[c]].bits |= (uint64_t) 1 << c;
  (void) n;
}
static inline unsigned int num_possible_cpus (void) { return (unsigned int) kshim_nr_possible; }
static inline const struct cpumask *cpumask_of_node (int node)
{
  if (node < 0 || node >= KSHIM_MAX_NODES)
    kshim_fail ("cpumask_of_node range", "cpumask_of_node: node out of range");
  return &kshim_node_mask[node];
}
static inline int cpumask_weight (const struct cpumask *m) { return __builtin_popcountll (m->bits); }
#define for_each_possible_cpu(cpu) for ((cpu) = 0; (cpu) < kshim_nr_possible; (cpu)++)
#define for_each_cpu(cpu, mask) \
  for ((cpu) = 0; (cpu) < KSHIM_MAX_CPUS; (cpu)++) \
    if (!(((mask)->bits >> (cpu)) & 1)) { } else
#define for_each_node_with_cpus(node) \
  for ((node) = 0; (node) < kshim_nr_online_nodes; (node)++) \
    if (!cpumask_weight (cpumask_of_node (node))) { } else
static inline int get_cpu (void) { return kshim_current_cpu; }
static inline void put_cpu (void) { }

/* ---- per-cpu: one slot per possible cpu id, zeroed like alloc_percpu ---- */
static inline void *kshim_alloc_percpu (size_t size)
{
  if (kshim_should_fail ())
    return NULL;
  return calloc (KSHIM_MAX_CPUS, size);
}
#define alloc_percpu(type) ((type *) kshim_alloc_percpu (sizeof (type)))
static inline int kshim_cpu_check (int cpu)
{
  if (cpu < 0 || cpu >= KSHIM_MAX_CPUS)
    kshim_fail ("per_cpu_ptr range", "per_cpu_ptr: cpu id out of range");
  return cpu;
}
#define per_cpu_ptr(ptr, cpu) (&(ptr)[kshim_cpu_check (cpu)])
static inline void free_percpu (void *p) { free (p); }

/* ---- sysfs / driver model ---- */
struct device_driver { const char *name; };
struct device { struct device_driver *driver; void *driver_data; };
static inline void dev_set_drvdata (struct device *d, void *p) { d->driver_data = p; }
static inline void *dev_get_drvdata (const struct device *d) { return d->driver_data; }
struct pci_dev { struct device dev; };
struct driver_attribute {
  ssize_t (*show) (struct device_driver *, char *);
  ssize_t (*store) (struct device_driver *, const char *, size_t);
};
#define DRIVER_ATTR_RW(_name) \
  struct driver_attribute driver_attr_##_name = { _name##_show, _name##_store }
static inline int driver_create_file (struct device_driver *d, const struct driver_attribute *a)
{ (void) d; (void) a; return 0; }
static inline void driver_remove_file (struct device_driver *d, const struct driver_attribute *a)
{ (void) d; (void) a; }
static inline int sysfs_emit (char *buf, const char *fmt, ...)
{
  va_list ap;
  int n;
  va_start (ap, fmt);
  n = vsnprintf (buf, PAGE_SIZE, fmt, ap);
  va_end (ap);
  return n;
}
/* lib/string.c semantics: equal, or equal up to one trailing newline */
static inline bool sysfs_streq (const char *s1, const char *s2)
{
  while (*s1 && *s1 == *s2) {
    s1++;
    s2++;
  }
  if (*s1 == *s2)
    return true;
  if (!*s1 && *s2 == '\n' && !s2[1])
    return true;
  if (*s1 == '\n' && !s1[1] && !*s2)
    return true;
  return false;
}
/* lib/kstrtox.c semantics */
static inline int kstrtobool (const char *s, bool *res)
{
  if (!s)
    return -EINVAL;
  switch (s[0]) {
  case 'y': case 'Y': case 't': case 'T': case '1':
    *res = true;
    return 0;
  case 'n': case 'N': case 'f': case 'F': case '0':
    *res = false;
    return 0;
  case 'o': case 'O':
    switch (s[1]) {
    case 'n': case 'N':
      *res = true;
      return 0;
    case 'f': case 'F':
      *res = false;
      return 0;
    default:
      break;
    }
    break;
  default:
    break;
  }
  return -EINVAL;
}

/* ---- pages and mempool ---- */
struct page { unsigned char data[PAGE_SIZE]; };
static inline void *page_address (struct page *p) { return p->data; }
typedef struct { long outstanding; } mempool_t;
static inline mempool_t *mempool_create_page_pool (int min_nr, int order)
{
  (void) min_nr; (void) order;
  return calloc (1, sizeof (mempool_t));
}
static inline void *mempool_alloc (mempool_t *pool, gfp_t gfp)
{
  void *p;
  (void) gfp;
  if (kshim_should_fail ())
    return NULL;
  p = calloc (1, sizeof (struct page));
  if (p)
    pool->outstanding++;
  return p;
}
static inline void mempool_free (void *elem, mempool_t *pool)
{
  if (!elem)
    return;
  pool->outstanding--;
  free (elem);
}
static inline void mempool_destroy (mempool_t *pool) { free (pool); }

/* ---- scatterlists ---- */
struct scatterlist {
  void        *buf;
  unsigned int length;
  int          last;              /* sg_mark_end */
  int          kshim_mapped_dir;  /* 0 = not mapped, else direction + 1 */
  dma_addr_t   dma_address;
  unsigned int dma_length;
};
#define sg_dma_address(sg) ((sg)->dma_address)
#define sg_dma_len(sg)     ((sg)->dma_length)
static inline int sg_nents (struct scatterlist *sg)
{
  int n = 0;
  for (; sg; sg++) {
    n++;
    if (sg->last)
      break;
  }
  return n;
}
static inline size_t sg_copy_to_buffer (struct scatterlist *sgl, unsigned int nents,
                                        void *buf, size_t buflen)
{
  size_t done = 0;
  unsigned int i;
  for (i = 0; i < nents && done < buflen; i++) {
    size_t n = sgl[i].length;
    if (n > buflen - done)
      n = buflen - done;
    memcpy ((char *) buf + done, sgl[i].buf, n);
    done += n;
    if (sgl[i].last)
      break;
  }
  return done;
}

/* ---- DMA API with a ledger ---- */
enum dma_data_direction {
  DMA_BIDIRECTIONAL = 0,
  DMA_TO_DEVICE = 1,
  DMA_FROM_DEVICE = 2,
  DMA_NONE = 3,
};
#define DMA_MAPPING_ERROR (~(dma_addr_t) 0)
static long     kshim_dma_live;        /* mapped sg entries + mapped pages */
static uint32_t kshim_dma_fail_mask;   /* bit i set: the i-th map call fails */
static int      kshim_dma_map_calls;

static inline bool kshim_dma_should_fail (void)
{
  int i = kshim_dma_map_calls++;
  return i < 32 && ((kshim_dma_fail_mask >> i) & 1);
}
static inline int dma_map_sg (struct device *dev, struct scatterlist *sg, int nents,
                              enum dma_data_direction dir)
{
  int i;
  (void) dev;
  if (kshim_dma_should_fail ())
    return 0;
  for (i = 0; i < nents; i++) {
    if (sg[i].kshim_mapped_dir)
      kshim_fail ("dma_map_sg double map", "dma_map_sg: entry already mapped");
    sg[i].kshim_mapped_dir = (int) dir + 1;
    sg[i].dma_address = (dma_addr_t) (uintptr_t) sg[i].buf;
    sg[i].dma_length = sg[i].length;
    kshim_dma_live++;
  }
  return nents;
}
static inline void dma_unmap_sg (struct device *dev, struct scatterlist *sg, int nents,
                                 enum dma_data_direction dir)
{
  int i;
  (void) dev;
  for (i = 0; i < nents; i++) {
    if (!sg[i].kshim_mapped_dir) {
      kshim_fail ("dma_unmap_sg unmapped", "dma_unmap_sg: entry not mapped");
      continue;
    }
    if (sg[i].kshim_mapped_dir != (int) dir + 1)
      kshim_fail ("dma_unmap_sg direction",
                  "dma_unmap_sg: direction differs from the one it was mapped with");
    sg[i].kshim_mapped_dir = 0;
    kshim_dma_live--;
  }
}
#define KSHIM_MAX_PAGE_MAPS 16
static struct { dma_addr_t addr; size_t size; int dir; int used; }
  kshim_page_maps[KSHIM_MAX_PAGE_MAPS];
static inline dma_addr_t dma_map_page (struct device *dev, struct page *page, size_t offset,
                                       size_t size, enum dma_data_direction dir)
{
  int i;
  (void) dev;
  if (kshim_dma_should_fail ())
    return DMA_MAPPING_ERROR;
  for (i = 0; i < KSHIM_MAX_PAGE_MAPS; i++)
    if (!kshim_page_maps[i].used) {
      kshim_page_maps[i].used = 1;
      kshim_page_maps[i].addr = (dma_addr_t) (uintptr_t) page->data + offset;
      kshim_page_maps[i].size = size;
      kshim_page_maps[i].dir = (int) dir;
      kshim_dma_live++;
      return kshim_page_maps[i].addr;
    }
  return DMA_MAPPING_ERROR;
}
static inline int dma_mapping_error (struct device *dev, dma_addr_t addr)
{
  (void) dev;
  return addr == DMA_MAPPING_ERROR;
}
static inline void dma_unmap_page (struct device *dev, dma_addr_t addr, size_t size,
                                   enum dma_data_direction dir)
{
  int i;
  (void) dev;
  for (i = 0; i < KSHIM_MAX_PAGE_MAPS; i++)
    if (kshim_page_maps[i].used && kshim_page_maps[i].addr == addr) {
      if (kshim_page_maps[i].size != size)
        kshim_fail ("dma_unmap_page size", "dma_unmap_page: size differs from map");
      if (kshim_page_maps[i].dir != (int) dir)
        kshim_fail ("dma_unmap_page direction", "dma_unmap_page: direction differs from map");
      kshim_page_maps[i].used = 0;
      kshim_dma_live--;
      return;
    }
  kshim_fail ("dma_unmap_page unmapped", "dma_unmap_page: address not mapped");
}
static inline void *dma_alloc_coherent (struct device *dev, size_t size, dma_addr_t *handle,
                                        gfp_t gfp)
{
  void *p;
  (void) dev; (void) gfp;
  if (kshim_should_fail ())
    return NULL;
  p = calloc (1, size);
  if (!p)
    return NULL;
  *handle = (dma_addr_t) (uintptr_t) p;
  kshim_live_coherent++;
  return p;
}
static inline void dma_free_coherent (struct device *dev, size_t size, void *cpu,
                                      dma_addr_t handle)
{
  (void) dev; (void) size;
  if ((dma_addr_t) (uintptr_t) cpu != handle)
    kshim_fail ("dma_free_coherent handle", "dma_free_coherent: handle does not match");
  kshim_live_coherent--;
  free (cpu);
}

/* ---- crypto API (the subset an acomp driver touches) ---- */
#define CRYPTO_ALG_ASYNC 0x00000080
typedef void (*crypto_completion_t) (void *data, int err);
struct crypto_tfm { void *alg; char __crt_ctx[128] __attribute__((aligned(16))); };
struct crypto_acomp { struct crypto_tfm base; };
struct crypto_async_request {
  struct crypto_tfm  *tfm;
  crypto_completion_t complete;
  void               *data;
  u32                 flags;
};
struct acomp_req {
  struct crypto_async_request base;
  struct scatterlist *src;
  struct scatterlist *dst;
  unsigned int slen;
  unsigned int dlen;
  char __ctx[128] __attribute__((aligned(16)));
};
struct crypto_alg {
  const char    *cra_name;
  const char    *cra_driver_name;
  u32            cra_flags;
  unsigned int   cra_ctxsize;
  unsigned int   cra_reqsize;
  struct module *cra_module;
  int            cra_priority;
};
struct acomp_alg {
  int  (*init) (struct crypto_acomp *tfm);
  void (*exit) (struct crypto_acomp *tfm);
  int  (*compress) (struct acomp_req *req);
  int  (*decompress) (struct acomp_req *req);
  struct crypto_alg base;
};
static inline void *crypto_tfm_ctx (struct crypto_tfm *tfm) { return tfm->__crt_ctx; }
static inline struct crypto_tfm *crypto_acomp_tfm (struct crypto_acomp *t) { return &t->base; }
static inline void *acomp_request_ctx (struct acomp_req *req) { return req->__ctx; }
static inline void acomp_request_complete (struct acomp_req *req, int err)
{
  req->base.complete (req->base.data, err);
}

#define KSHIM_MAX_ALGS 4
static struct acomp_alg *kshim_registered[KSHIM_MAX_ALGS];
static int kshim_register_fail;   /* non-zero: the next register fails with -ENOMEM */
static inline int crypto_register_acomp (struct acomp_alg *alg)
{
  int i;
  if (kshim_register_fail) {
    kshim_register_fail = 0;
    return -ENOMEM;
  }
  for (i = 0; i < KSHIM_MAX_ALGS; i++)
    if (kshim_registered[i] == alg)
      return -EEXIST;   /* __crypto_register_alg: if (q == alg) goto err */
  for (i = 0; i < KSHIM_MAX_ALGS; i++)
    if (!kshim_registered[i]) {
      kshim_registered[i] = alg;
      return 0;
    }
  return -ENOMEM;
}
static inline void crypto_unregister_acomp (struct acomp_alg *alg)
{
  int i;
  for (i = 0; i < KSHIM_MAX_ALGS; i++)
    if (kshim_registered[i] == alg) {
      kshim_registered[i] = NULL;
      return;
    }
  kshim_fail ("crypto_unregister_acomp unknown", "unregistering an alg never registered");
}

/* Software deflate fallback (ACOMP_FBREQ_ON_STACK + crypto_acomp_*):
** the test decides what it returns. */
static int kshim_sw_calls;
static int (*kshim_sw_hook) (struct acomp_req *req, bool compress);
#define ACOMP_FBREQ_ON_STACK(name, req) struct acomp_req *name = (req)
static inline int crypto_acomp_compress (struct acomp_req *req)
{
  kshim_sw_calls++;
  if (kshim_sw_hook)
    return kshim_sw_hook (req, true);
  req->dlen = req->slen;
  return 0;
}
static inline int crypto_acomp_decompress (struct acomp_req *req)
{
  kshim_sw_calls++;
  if (kshim_sw_hook)
    return kshim_sw_hook (req, false);
  return 0;
}

#endif /* KSHIM_H */
