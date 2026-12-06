/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kshim.h — the userspace stand-in for the generic kernel facilities
** net/sunrpc/auth_unix.c (Linux v7.4-rc2) uses: fixed-width types, a few
** compiler macros, ERR_PTR, refcounts, the slab allocator (with failure
** injection), a kmalloc mempool, call_rcu, kuid/kgid and user namespaces,
** set_bit and byte order.  Everything here is written for the tests on top
** of libc only: no header from $(KERNEL)/tools/include is reached, every
** <linux/...> include of the target resolves to a file in shim/.
**
** What the stand-ins keep, because the target or the tests rely on it:
**   - kmalloc (n) is malloc (n) of exactly n bytes (ASan sees an overrun);
**     the next `kshim_fail_next` kmalloc calls return NULL;
**   - `kshim_live` counts objects the code under test holds: every kmalloc
**     and every element taken from a mempool reserve, minus every kfree and
**     every element given back;
**   - a mempool tries the allocator first and its reserve second, never
**     waits (GFP_NOWAIT is all the target asks for), and mempool_free
**     refills the reserve before it frees (mm/mempool.c:mempool_free);
**   - call_rcu only queues: the callback runs when the test calls
**     kshim_rcu_run (), so memory stays allocated "until the grace period";
**   - a user namespace maps ids through one extent per map (the shape of
**     one /proc/<pid>/uid_map line); an unmapped id is munged to 65534.
** Locks, GFP flags and module plumbing are ignored. */

#ifndef KSHIM_H
#define KSHIM_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "hegel_c.h"

/* ---- types ---- */

typedef unsigned char      __u8;
typedef unsigned short     __u16;
typedef unsigned int       __u32;
typedef unsigned long long __u64;
typedef __u8  u8;
typedef __u16 u16;
typedef __u32 u32;
typedef __u64 u64;
typedef __u32 __be32;
typedef unsigned int gfp_t;

struct module;

/* ---- compiler and build plumbing ---- */

#define likely(x)   (x)
#define unlikely(x) (x)
#define __init
#define __exit
#define IS_ENABLED(option) 0
#define THIS_MODULE ((struct module *) 0)
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

#define GFP_KERNEL 0x1u
#define GFP_NOWAIT 0x2u

#define __NEW_UTS_LEN 64

/* ---- error pointers ---- */

#define MAX_ERRNO 4095

static inline void *ERR_PTR (long error)
{
  return (void *) error;
}

static inline long PTR_ERR (const void *ptr)
{
  return (long) ptr;
}

static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long) ptr >= (unsigned long) -MAX_ERRNO;
}

/* ---- refcounts ---- */

typedef struct {
  int refs;
} refcount_t;

#define REFCOUNT_INIT(n) { (n) }

static inline void refcount_set (refcount_t *r, int n)
{
  r->refs = n;
}

static inline unsigned int refcount_read (const refcount_t *r)
{
  return (unsigned int) r->refs;
}

static inline void refcount_inc (refcount_t *r)
{
  if (r->refs <= 0)
    hegel_fail ("refcount_inc on a zero refcount (the kernel would WARN: use-after-free)");
  r->refs++;
}

static inline bool refcount_inc_not_zero (refcount_t *r)
{
  if (r->refs == 0)
    return false;
  r->refs++;
  return true;
}

static inline bool refcount_dec_and_test (refcount_t *r)
{
  if (r->refs <= 0)
    hegel_fail ("refcount_dec_and_test underflow (the kernel would WARN)");
  return --r->refs == 0;
}

/* ---- lists (types only: the target never walks one) ---- */

struct list_head {
  struct list_head *next, *prev;
};

struct hlist_node {
  struct hlist_node *next, **pprev;
};

/* ---- RCU: callbacks wait for kshim_rcu_run () ---- */

struct rcu_head {
  struct rcu_head *next;
  void (*func) (struct rcu_head *head);
};

static struct rcu_head *kshim_rcu_pending;
static long kshim_rcu_npending;

static inline void call_rcu (struct rcu_head *head, void (*func) (struct rcu_head *head))
{
  head->func = func;
  head->next = kshim_rcu_pending;
  kshim_rcu_pending = head;
  kshim_rcu_npending++;
}

/* The grace period ends: run every queued callback.  Returns how many ran. */
static inline long kshim_rcu_run (void)
{
  long ran = 0;

  while (kshim_rcu_pending != NULL) {
    struct rcu_head *head = kshim_rcu_pending;

    kshim_rcu_pending = head->next;
    kshim_rcu_npending--;
    head->func (head);
    ran++;
  }
  return ran;
}

/* ---- slab ---- */

static long kshim_live;          /* objects held by the code under test */
static long kshim_kmalloc_calls; /* kmalloc calls so far, failed ones included */
static long kshim_fail_next;     /* the next N kmalloc calls return NULL */

static inline void *kmalloc (size_t size, gfp_t gfp)
{
  void *p;

  (void) gfp;
  kshim_kmalloc_calls++;
  if (kshim_fail_next > 0) {
    kshim_fail_next--;
    return NULL;
  }
  p = malloc (size);
  if (p == NULL) {
    fprintf (stderr, "kshim: host malloc failed\n");
    abort ();
  }
  kshim_live++;
  return p;
}

static inline void kfree (const void *p)
{
  if (p == NULL)
    return;
  kshim_live--;
  free ((void *) p);
}

/* kmalloc_obj (*ptr, gfp): one object of the pointed-to type.  The GFP
** argument is accepted and dropped. */
#define kmalloc_obj(VAR_OR_TYPE, ...) \
  ((__typeof__ (VAR_OR_TYPE) *) kmalloc (sizeof (__typeof__ (VAR_OR_TYPE)), GFP_KERNEL))

/* ---- mempool over kmalloc ---- */

typedef struct mempool {
  int     min_nr;    /* size of the reserve */
  int     curr_nr;   /* elements in the reserve now */
  size_t  size;      /* element size */
  void ** elements;
} mempool_t;

static inline mempool_t *mempool_create_kmalloc_pool (int min_nr, size_t size)
{
  mempool_t *pool = malloc (sizeof (*pool));
  int i;

  if (pool == NULL)
    abort ();
  pool->min_nr = min_nr;
  pool->curr_nr = 0;
  pool->size = size;
  pool->elements = malloc ((size_t) min_nr * sizeof (void *));
  if (pool->elements == NULL)
    abort ();
  for (i = 0; i < min_nr; i++) {
    void *element = malloc (size);

    if (element == NULL)
      abort ();
    pool->elements[pool->curr_nr++] = element;
  }
  return pool;
}

static inline void mempool_destroy (mempool_t *pool)
{
  if (pool == NULL)
    return;
  while (pool->curr_nr > 0)
    free (pool->elements[--pool->curr_nr]);
  free (pool->elements);
  free (pool);
}

/* The allocator first, the reserve second, NULL when both are empty (the
** behaviour of mempool_alloc for a gfp mask that cannot sleep). */
static inline void *mempool_alloc (mempool_t *pool, gfp_t gfp)
{
  void *element = kmalloc (pool->size, gfp);

  if (element != NULL)
    return element;
  if (pool->curr_nr > 0) {
    element = pool->elements[--pool->curr_nr];
    kshim_live++;
    return element;
  }
  return NULL;
}

static inline void mempool_free (void *element, mempool_t *pool)
{
  if (element == NULL)
    return;
  if (pool->curr_nr < pool->min_nr) {
    pool->elements[pool->curr_nr++] = element;
    kshim_live--;
    return;
  }
  kfree (element);
}

/* ---- kuid / kgid and user namespaces ---- */

typedef struct {
  uid_t val;
} kuid_t;

typedef struct {
  gid_t val;
} kgid_t;

static inline bool uid_eq (kuid_t left, kuid_t right)
{
  return left.val == right.val;
}

static inline bool gid_eq (kgid_t left, kgid_t right)
{
  return left.val == right.val;
}

/* One extent: kernel ids lower_first .. lower_first + count - 1 appear in
** the namespace as first .. first + count - 1. */
struct kshim_idmap {
  u32 first;
  u32 lower_first;
  u32 count;
};

struct user_namespace {
  struct kshim_idmap uid_map;
  struct kshim_idmap gid_map;
};

#define KSHIM_OVERFLOW_ID 65534u

/* The initial namespace: identity over every valid id (0xffffffff is the
** invalid id and stays unmapped). */
static struct user_namespace init_user_ns = {
  .uid_map = { 0, 0, 0xffffffffu },
  .gid_map = { 0, 0, 0xffffffffu },
};

static inline u32 kshim_map_id_up (const struct kshim_idmap *map, u32 id)
{
  if (id >= map->lower_first && id - map->lower_first < map->count)
    return map->first + (id - map->lower_first);
  return (u32) -1;
}

static inline uid_t from_kuid_munged (struct user_namespace *to, kuid_t kuid)
{
  u32 uid = kshim_map_id_up (&to->uid_map, kuid.val);

  return uid == (u32) -1 ? KSHIM_OVERFLOW_ID : uid;
}

static inline gid_t from_kgid_munged (struct user_namespace *to, kgid_t kgid)
{
  u32 gid = kshim_map_id_up (&to->gid_map, kgid.val);

  return gid == (u32) -1 ? KSHIM_OVERFLOW_ID : gid;
}

/* ---- bit operations ---- */

static inline void set_bit (long nr, unsigned long *addr)
{
  *addr |= 1UL << nr;
}

static inline bool test_bit (long nr, const unsigned long *addr)
{
  return (*addr >> nr) & 1UL;
}

/* ---- byte order (little-endian host) ----
** Pure arithmetic, so that cpu_to_be32 (constant) is an integer constant
** expression: the target uses such values as case labels.  The argument is
** evaluated four times; the target never passes one with side effects. */

#define KSHIM_SWAB32(x) \
  ((u32) ((((u32) (x) & 0x000000ffu) << 24) | (((u32) (x) & 0x0000ff00u) << 8) | \
          (((u32) (x) & 0x00ff0000u) >> 8)  | (((u32) (x) & 0xff000000u) >> 24)))

#define cpu_to_be32(x) ((__be32) KSHIM_SWAB32 (x))
#define be32_to_cpu(x) ((u32) KSHIM_SWAB32 (x))

static inline u32 be32_to_cpup (const __be32 *p)
{
  return KSHIM_SWAB32 (*p);
}

#endif /* KSHIM_H */
