/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kshim.h: the userspace stand-in for every kernel header fs/kernfs/dir.c,
** fs/kernfs/symlink.c, kernfs-internal.h, include/linux/kernfs.h and the
** kernel's own rbtree (include/linux/rbtree*.h + lib/rbtree.c) need.  Every
** shim/linux/<x>.h is a one-line forwarder to this file, except kernfs.h and
** rbtree*.h, which forward to the real kernel headers.
**
** Written for these tests (no kernel code copied).  What it models:
**  - allocations are counted (kshim_live) so a test can assert that tearing a
**    hierarchy down frees every node and name; one allocation can be made to
**    fail (kshim_fail_at_alloc) to walk error paths;
**  - RCU frees are queued and run by kshim_rcu_flush(): a grace period;
**  - rw_semaphores and spinlocks are counted: taking one that would block in a
**    single thread (self-deadlock) or releasing one not held fails the test,
**    and lockdep_assert_held*() is checked;
**  - WARN*() / BUG_ON() reached fail the test (hegel_fail_with_origin);
**  - wait_event()/schedule() that would sleep forever fail the test;
**  - the dcache name hash is replaceable (kshim_hash_mode) so tests can force
**    hash collisions: kernfs must order and find entries correctly whatever
**    the hash;
**  - the idr is a small list with a settable starting cursor
**    (kshim_idr_start_cursor), to reach the cyclic wrap of inode numbers. */

#ifndef KSHIM_H
#define KSHIM_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>
#include <limits.h>
#include <errno.h>
#include <sys/types.h>

#include "hegel_c.h"

#define CONFIG_KERNFS 1

/* ---- compiler bits ---- */
#define __rcu
#define __user
#define __init
#define __ro_after_init
#define __must_check
#ifndef __always_inline
#define __always_inline inline __attribute__((always_inline))
#endif
#define __releases(...)
#define __acquires(...)
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define READ_ONCE(x)     (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define data_race(x)     (x)
#define _RET_IP_ 0UL
#define EXPORT_SYMBOL(sym)
#define EXPORT_SYMBOL_GPL(sym)

#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint32_t __u32;
typedef unsigned short umode_t;
typedef unsigned int __poll_t;
typedef unsigned int gfp_t;

#define GFP_KERNEL 0u
#define GFP_ATOMIC 1u

typedef struct { uid_t val; } kuid_t;
typedef struct { gid_t val; } kgid_t;
#define GLOBAL_ROOT_UID ((kuid_t) { 0 })
#define GLOBAL_ROOT_GID ((kgid_t) { 0 })
#define KUIDT_INIT(v) ((kuid_t) { (uid_t) (v) })
#define KGIDT_INIT(v) ((kgid_t) { (gid_t) (v) })
static inline bool uid_eq (kuid_t a, kuid_t b) { return a.val == b.val; }
static inline bool gid_eq (kgid_t a, kgid_t b) { return a.val == b.val; }

struct timespec64 { s64 tv_sec; long tv_nsec; };
static inline void ktime_get_real_ts64 (struct timespec64 *ts)
{
  ts->tv_sec = 0;
  ts->tv_nsec = 0;
}

/* ---- mode bits (not from <sys/stat.h>: it can pull <linux/stat.h>) ---- */
#ifndef S_IFMT
#define S_IFMT   0170000
#define S_IFSOCK 0140000
#define S_IFLNK  0120000
#define S_IFREG  0100000
#define S_IFBLK  0060000
#define S_IFDIR  0040000
#define S_IFCHR  0020000
#define S_IFIFO  0010000
#define S_ISUID  0004000
#define S_ISGID  0002000
#define S_ISVTX  0001000
#define S_IRWXU  00700
#define S_IRUSR  00400
#define S_IWUSR  00200
#define S_IXUSR  00100
#define S_IRWXG  00070
#define S_IRGRP  00040
#define S_IWGRP  00020
#define S_IXGRP  00010
#define S_IRWXO  00007
#define S_IROTH  00004
#define S_IWOTH  00002
#define S_IXOTH  00001
#endif
#define S_IRWXUGO (S_IRWXU | S_IRWXG | S_IRWXO)
#define S_IALLUGO (S_ISUID | S_ISGID | S_ISVTX | S_IRWXUGO)
#define S_IRUGO   (S_IRUSR | S_IRGRP | S_IROTH)
#define S_IWUGO   (S_IWUSR | S_IWGRP | S_IWOTH)
#define S_IXUGO   (S_IXUSR | S_IXGRP | S_IXOTH)

#ifndef PAGE_SIZE
#define PAGE_SIZE 4096UL
#endif

/* ---- failures ---- */
static void kshim_fail_at (const char *what, const char *file, int line, const char *msg)
{
  char origin[256], text[900];
  snprintf (origin, sizeof origin, "%s at %s:%d", what, file, line);
  snprintf (text, sizeof text, "%s at %s:%d: %s", what, file, line, msg ? msg : "");
  hegel_fail_with_origin (origin, text);
}

static void kshim_warn_fmt (const char *file, int line, const char *fmt, ...)
{
  char msg[600];
  va_list ap;
  va_start (ap, fmt);
  vsnprintf (msg, sizeof msg, fmt, ap);
  va_end (ap);
  kshim_fail_at ("WARN", file, line, msg);
}

#define WARN_ON(c) ({ \
  int __kw = !!(c); \
  if (__kw) kshim_fail_at ("WARN_ON", __FILE__, __LINE__, #c); \
  __kw; })
#define WARN_ON_ONCE(c) WARN_ON (c)
#define WARN(c, ...) ({ \
  int __kw = !!(c); \
  if (__kw) kshim_warn_fmt (__FILE__, __LINE__, __VA_ARGS__); \
  __kw; })
#define WARN_ONCE(c, ...) WARN (c, __VA_ARGS__)
#define BUG_ON(c) do { if (c) kshim_fail_at ("BUG_ON", __FILE__, __LINE__, #c); } while (0)
#define BUG() kshim_fail_at ("BUG", __FILE__, __LINE__, "")

#define KERN_WARNING ""
#define KERN_ERR ""
#define pr_cont(...)  do { } while (0)
#define pr_debug(...) do { } while (0)
#define pr_warn(...)  do { } while (0)
#define pr_err(...)   do { } while (0)

/* ---- errors ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void *ptr) { return (long) ptr; }
static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long) ptr >= (unsigned long) -MAX_ERRNO;
}
static inline bool IS_ERR_OR_NULL (const void *ptr) { return !ptr || IS_ERR (ptr); }

/* ---- allocations (counted; one can be made to fail) ---- */
static long kshim_live;            /* live kmalloc/kzalloc/kstrdup/kmem_cache objects */
static long kshim_alloc_count;     /* allocations attempted so far */
static long kshim_fail_at_alloc = -1;  /* fail the allocation with this count */
static long kshim_failed_allocs;   /* how many were failed */

static bool kshim_alloc_should_fail (void)
{
  kshim_alloc_count++;
  if (kshim_alloc_count == kshim_fail_at_alloc) {
    kshim_failed_allocs++;
    return true;
  }
  return false;
}

static void *kshim_malloc (size_t n)
{
  void *p;
  if (kshim_alloc_should_fail ())
    return NULL;
  p = malloc (n ? n : 1);
  if (p)
    kshim_live++;
  return p;
}

static void *kshim_zalloc (size_t n)
{
  void *p;
  if (kshim_alloc_should_fail ())
    return NULL;
  p = calloc (1, n ? n : 1);
  if (p)
    kshim_live++;
  return p;
}

static void kfree (const void *p)
{
  if (!p)
    return;
  free ((void *) p);
  kshim_live--;
}

#define kmalloc(n, gfp) kshim_malloc (n)
#define kzalloc(n, gfp) kshim_zalloc (n)
#define kzalloc_obj(x, ...) ((typeof (&(x))) kshim_zalloc (sizeof (x)))
#define kmalloc_obj(x, ...) ((typeof (&(x))) kshim_malloc (sizeof (x)))

struct kmem_cache { size_t size; };
#define kmem_cache_zalloc(c, gfp) kshim_zalloc ((c)->size)
#define kmem_cache_free(c, p) kfree (p)

static const char *kstrdup_const (const char *s, gfp_t gfp)
{
  size_t n;
  char *p;
  (void) gfp;
  if (!s)
    return NULL;
  n = strlen (s) + 1;
  p = kshim_malloc (n);
  if (p)
    memcpy (p, s, n);
  return p;
}
static inline void kfree_const (const void *p) { kfree (p); }
static inline bool is_kernel_rodata (unsigned long addr) { (void) addr; return false; }

/* __free(kfree) */
static inline void kshim_cleanup_kfree (void *pp) { kfree (*(void **) pp); }
#define __free(name) __attribute__((cleanup (kshim_cleanup_##name)))

/* ---- strings ---- */
/* Named kshim_strscpy (+ macro) so it never clashes with a libc strscpy
** that recent glibc may declare in <string.h>. */
static ssize_t kshim_strscpy (char *dst, const char *src, size_t size)
{
  size_t len;
  if (size == 0)
    return -E2BIG;
  len = strnlen (src, size);
  if (len == size) {
    memcpy (dst, src, size - 1);
    dst[size - 1] = '\0';
    return -E2BIG;
  }
  memcpy (dst, src, len + 1);
  return (ssize_t) len;
}
#define strscpy kshim_strscpy

/* strsep: glibc provides it, but spell it out so no feature-test macro is
** needed and the behaviour is pinned (kernfs_walk_ns relies on it). */
static char *kshim_strsep (char **stringp, const char *delim)
{
  char *start = *stringp, *p;
  if (!start)
    return NULL;
  p = start + strcspn (start, delim);
  if (*p) {
    *p = '\0';
    *stringp = p + 1;
  } else {
    *stringp = NULL;
  }
  return start;
}
#define strsep kshim_strsep

static int scnprintf (char *buf, size_t size, const char *fmt, ...)
{
  va_list ap;
  int i;
  if (size == 0)
    return 0;
  va_start (ap, fmt);
  i = vsnprintf (buf, size, fmt, ap);
  va_end (ap);
  if (i < 0)
    return 0;
  if ((size_t) i < size)
    return i;
  return (int) (size - 1);
}

/* ---- dcache name hash, replaceable ----
** 0 = a mixing hash (few collisions), 1 = salt + length (many collisions),
** 2 = constant 0 (kernfs clamps it to 2), 3 = constant 0x7fffffff (kernfs
** clamps it to INT_MAX - 1). */
static int kshim_hash_mode;

#define init_name_hash(salt) ((unsigned long) (salt))
static inline unsigned long partial_name_hash (unsigned long c, unsigned long prevhash)
{
  switch (kshim_hash_mode) {
  case 0:  return (prevhash ^ (c & 0xff)) * 0x100000001b3UL + 0x9e37UL;
  case 1:  return prevhash + 1;
  default: return prevhash;
  }
}
static inline unsigned int end_name_hash (unsigned long hash)
{
  switch (kshim_hash_mode) {
  case 0:  return (unsigned int) (hash ^ (hash >> 29) ^ (hash >> 41));
  case 1:  return (unsigned int) hash;
  case 2:  return 0;
  default: return 0x7fffffffU;
  }
}

static inline u32 hash_ptr (const void *ptr, unsigned int bits)
{
  return (u32) (((uintptr_t) ptr >> 4) & ((1u << bits) - 1));
}

/* ---- atomics (single-threaded, wrapping) ---- */
typedef struct { int counter; } atomic_t;
static inline int  atomic_read (const atomic_t *v) { return v->counter; }
static inline void atomic_set (atomic_t *v, int i) { v->counter = i; }
static inline void atomic_add (int i, atomic_t *v)
{
  v->counter = (int) ((unsigned int) v->counter + (unsigned int) i);
}
static inline void atomic_sub (int i, atomic_t *v)
{
  v->counter = (int) ((unsigned int) v->counter - (unsigned int) i);
}
static inline void atomic_inc (atomic_t *v) { atomic_add (1, v); }
static inline int  atomic_dec_return (atomic_t *v) { atomic_sub (1, v); return v->counter; }
static inline bool atomic_dec_and_test (atomic_t *v) { return atomic_dec_return (v) == 0; }
static inline bool atomic_inc_unless_negative (atomic_t *v)
{
  if (v->counter < 0)
    return false;
  atomic_inc (v);
  return true;
}
static inline bool atomic_inc_not_zero (atomic_t *v)
{
  if (v->counter == 0)
    return false;
  atomic_inc (v);
  return true;
}

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void list_add (struct list_head *n, struct list_head *h)
{
  n->next = h->next;
  n->prev = h;
  h->next->prev = n;
  h->next = n;
}
static inline void list_del (struct list_head *e)
{
  e->prev->next = e->next;
  e->next->prev = e->prev;
}
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_for_each_entry(pos, head, member) \
  for (pos = list_entry ((head)->next, typeof (*pos), member); \
       &pos->member != (head); \
       pos = list_entry (pos->member.next, typeof (*pos), member))

/* ---- RCU: frees are queued until kshim_rcu_flush() (a grace period) ---- */
struct rcu_head { struct rcu_head *next; void (*func) (struct rcu_head *); };
typedef void (*rcu_callback_t) (struct rcu_head *);

struct kshim_rcu_ent { rcu_callback_t fn; struct rcu_head *head; void *ptr; };
static struct kshim_rcu_ent *kshim_rcu_q;
static size_t kshim_rcu_n, kshim_rcu_cap;

static void kshim_rcu_push (rcu_callback_t fn, struct rcu_head *head, void *ptr)
{
  if (kshim_rcu_n == kshim_rcu_cap) {
    size_t cap = kshim_rcu_cap ? 2 * kshim_rcu_cap : 64;
    struct kshim_rcu_ent *q = realloc (kshim_rcu_q, cap * sizeof *q);
    if (!q)
      abort ();
    kshim_rcu_q = q;
    kshim_rcu_cap = cap;
  }
  kshim_rcu_q[kshim_rcu_n].fn = fn;
  kshim_rcu_q[kshim_rcu_n].head = head;
  kshim_rcu_q[kshim_rcu_n].ptr = ptr;
  kshim_rcu_n++;
}

static void call_rcu (struct rcu_head *head, rcu_callback_t fn) { kshim_rcu_push (fn, head, NULL); }
#define kfree_rcu(ptr, field)     kshim_rcu_push (NULL, NULL, (void *) (ptr))
#define kfree_rcu_mightsleep(ptr) kshim_rcu_push (NULL, NULL, (void *) (ptr))

/* Run every queued callback (callbacks may queue more). */
static void kshim_rcu_flush (void)
{
  size_t i = 0;
  while (i < kshim_rcu_n) {
    struct kshim_rcu_ent e = kshim_rcu_q[i++];
    if (e.fn)
      e.fn (e.head);
    else
      kfree (e.ptr);
  }
  kshim_rcu_n = 0;
}

#define rcu_dereference(p)              (p)
#define rcu_dereference_raw(p)          (p)
#define rcu_dereference_check(p, c)     (p)
#define rcu_dereference_protected(p, c) (p)
#define rcu_access_pointer(p)           (p)
#define rcu_assign_pointer(p, v)        ((p) = (v))
#define RCU_INIT_POINTER(p, v)          ((p) = (v))
#define rcu_read_lock()   ((void) 0)
#define rcu_read_unlock() ((void) 0)

/* ---- cleanup.h guards: all the guarded locks here are untracked ---- */
#define guard(name) kshim_guard_##name
#define kshim_guard_rcu() ((void) 0)
#define kshim_guard_read_lock_irqsave(l) ((void) (l))
#define scoped_guard(name, ...) if (((void) (__VA_ARGS__)), 1)
#define DEFINE_CLASS(...)

/* ---- locks ---- */
struct rw_semaphore { int readers; int writer; };
#define init_rwsem(s) ((s)->readers = 0, (s)->writer = 0)

static void kshim_down_read (struct rw_semaphore *s, const char *f, int l)
{
  if (s->writer)
    kshim_fail_at ("rwsem self-deadlock (down_read while write-held)", f, l, "");
  s->readers++;
}
static void kshim_up_read (struct rw_semaphore *s, const char *f, int l)
{
  if (s->readers <= 0)
    kshim_fail_at ("rwsem up_read not held", f, l, "");
  s->readers--;
}
static void kshim_down_write (struct rw_semaphore *s, const char *f, int l)
{
  if (s->writer || s->readers)
    kshim_fail_at ("rwsem self-deadlock (down_write while held)", f, l, "");
  s->writer = 1;
}
static void kshim_up_write (struct rw_semaphore *s, const char *f, int l)
{
  if (!s->writer)
    kshim_fail_at ("rwsem up_write not held", f, l, "");
  s->writer = 0;
}
/* mode: 0 = held at all, 1 = held for read, 2 = held for write */
static void kshim_assert_held (struct rw_semaphore *s, int mode, const char *f, int l)
{
  bool ok = mode == 0 ? (s->readers > 0 || s->writer)
          : mode == 1 ? s->readers > 0
          : s->writer;
  if (!ok)
    kshim_fail_at ("lockdep_assert_held failed", f, l, "");
}
#define down_read(s)  kshim_down_read ((s), __FILE__, __LINE__)
#define up_read(s)    kshim_up_read ((s), __FILE__, __LINE__)
#define down_write(s) kshim_down_write ((s), __FILE__, __LINE__)
#define up_write(s)   kshim_up_write ((s), __FILE__, __LINE__)
#define lockdep_assert_held(s)       kshim_assert_held ((s), 0, __FILE__, __LINE__)
#define lockdep_assert_held_read(s)  kshim_assert_held ((s), 1, __FILE__, __LINE__)
#define lockdep_assert_held_write(s) kshim_assert_held ((s), 2, __FILE__, __LINE__)
#define lockdep_is_held(l) 1

#define rwsem_acquire_read(...) do { } while (0)
#define rwsem_acquire(...)      do { } while (0)
#define rwsem_release(...)      do { } while (0)
#define lock_contended(...)     do { } while (0)
#define lock_acquired(...)      do { } while (0)
struct lock_class_key { int dummy; };

typedef struct { int held; } spinlock_t;
#define DEFINE_SPINLOCK(x) spinlock_t x = { 0 }
#define spin_lock_init(lk) ((lk)->held = 0)
static void kshim_spin_lock (spinlock_t *lk, const char *f, int l)
{
  if (lk->held)
    kshim_fail_at ("spinlock self-deadlock", f, l, "");
  lk->held = 1;
}
static void kshim_spin_unlock (spinlock_t *lk, const char *f, int l)
{
  if (!lk->held)
    kshim_fail_at ("spin_unlock not held", f, l, "");
  lk->held = 0;
}
#define spin_lock(lk)       kshim_spin_lock ((lk), __FILE__, __LINE__)
#define spin_unlock(lk)     kshim_spin_unlock ((lk), __FILE__, __LINE__)
#define spin_lock_irq(lk)   kshim_spin_lock ((lk), __FILE__, __LINE__)
#define spin_unlock_irq(lk) kshim_spin_unlock ((lk), __FILE__, __LINE__)
#define spin_lock_irqsave(lk, fl) \
  do { (fl) = 0; kshim_spin_lock ((lk), __FILE__, __LINE__); } while (0)
#define spin_unlock_irqrestore(lk, fl) \
  do { (void) (fl); kshim_spin_unlock ((lk), __FILE__, __LINE__); } while (0)

typedef struct { int dummy; } rwlock_t;
#define rwlock_init(lk) ((void) (lk))
#define read_lock_irqsave(lk, fl)      do { (fl) = 0; (void) (lk); } while (0)
#define read_unlock_irqrestore(lk, fl) do { (void) (fl); (void) (lk); } while (0)
#define write_lock_irq(lk)   ((void) (lk))
#define write_unlock_irq(lk) ((void) (lk))

struct mutex { int held; };
#define mutex_init(m) ((m)->held = 0)
static inline void mutex_lock (struct mutex *m) { m->held = 1; }
static inline void mutex_unlock (struct mutex *m) { m->held = 0; }

/* ---- wait queues: nobody else can wake us up ---- */
typedef struct { int dummy; } wait_queue_head_t;
#define init_waitqueue_head(q) ((void) (q))
#define wake_up_all(q) ((void) (q))
#define wait_event(wq, cond) \
  do { if (!(cond)) kshim_fail_at ("wait_event would sleep forever", __FILE__, __LINE__, #cond); } while (0)
#define DEFINE_WAIT(w) int w __attribute__((unused)) = 0
#define TASK_UNINTERRUPTIBLE 2
#define prepare_to_wait(q, w, st) ((void) (q), (void) (w))
#define finish_wait(q, w) ((void) (q), (void) (w))
#define schedule() kshim_fail_at ("schedule() would sleep forever", __FILE__, __LINE__, "")

/* ---- idr: a small list, cyclic allocation as idr_alloc_cyclic() ---- */
struct kshim_idr_ent { long id; void *ptr; };
struct idr { struct kshim_idr_ent *ents; int n, cap; unsigned int next; };
static unsigned int kshim_idr_start_cursor;

static inline void idr_init (struct idr *idr)
{
  idr->ents = NULL;
  idr->n = idr->cap = 0;
  idr->next = kshim_idr_start_cursor;
}
static inline void idr_destroy (struct idr *idr)
{
  free (idr->ents);
  idr->ents = NULL;
  idr->n = idr->cap = 0;
}
static int kshim_idr_index (const struct idr *idr, long id)
{
  int i;
  for (i = 0; i < idr->n; i++)
    if (idr->ents[i].id == id)
      return i;
  return -1;
}
static inline void *idr_find (const struct idr *idr, unsigned long id)
{
  int i = kshim_idr_index (idr, (long) id);
  return i < 0 ? NULL : idr->ents[i].ptr;
}
static inline void *idr_remove (struct idr *idr, unsigned long id)
{
  int i = kshim_idr_index (idr, (long) id);
  void *p;
  if (i < 0)
    return NULL;
  p = idr->ents[i].ptr;
  idr->ents[i] = idr->ents[--idr->n];
  return p;
}
static long kshim_idr_scan (const struct idr *idr, long from, long max)
{
  long id;
  for (id = from; id <= max; id++)
    if (kshim_idr_index (idr, id) < 0)
      return id;
  return -1;
}
static int idr_alloc_cyclic (struct idr *idr, void *ptr, int start, int end, gfp_t gfp)
{
  long max = end > 0 ? (long) end - 1 : (long) INT_MAX;
  long id = (long) idr->next;
  long found;
  (void) gfp;
  if (id < start)
    id = start;
  if (kshim_alloc_should_fail ())
    return -ENOMEM;
  found = kshim_idr_scan (idr, id, max);
  if (found < 0 && id > start)
    found = kshim_idr_scan (idr, start, max);
  if (found < 0)
    return -ENOSPC;
  if (idr->n == idr->cap) {
    int cap = idr->cap ? 2 * idr->cap : 16;
    struct kshim_idr_ent *e = realloc (idr->ents, (size_t) cap * sizeof *e);
    if (!e)
      abort ();
    idr->ents = e;
    idr->cap = cap;
  }
  idr->ents[idr->n].id = found;
  idr->ents[idr->n].ptr = ptr;
  idr->n++;
  idr->next = (unsigned int) found + 1u;
  return (int) found;
}
#define idr_preload(gfp) ((void) 0)
#define idr_preload_end() ((void) 0)

/* ---- namespaces / security / xattrs ---- */
struct ns_common { u64 ns_id; };
struct kernfs_node;
static inline int security_kernfs_init_security (struct kernfs_node *kn_dir,
                                                 struct kernfs_node *kn)
{
  (void) kn_dir; (void) kn;
  return 0;
}
struct simple_xattr_limits { int dummy; };
struct simple_xattr_cache { int dummy; };
#define simple_xattrs_free(cache, head, freed) ((void) 0)
#define simple_xattr_cache_cleanup(cache) ((void) 0)
struct xattr_handler;

/* ---- VFS, just what dir.c/symlink.c touch ---- */
struct super_operations { int dummy; };
struct super_block { const struct super_operations *s_op; void *s_fs_info; };
struct inode { void *i_private; struct super_block *i_sb; unsigned long i_ino; umode_t i_mode; };
struct qstr { u32 len; const unsigned char *name; };
struct dentry {
  struct inode *d_inode;
  struct super_block *d_sb;
  struct qstr d_name;
  unsigned long d_time;
};
static inline struct inode *d_inode (const struct dentry *d) { return d->d_inode; }
static inline bool d_really_is_negative (const struct dentry *d) { return d->d_inode == NULL; }
static inline struct dentry *d_splice_alias (struct inode *inode, struct dentry *dentry)
{
  (void) inode; (void) dentry;
  return NULL;
}
static inline struct inode *ilookup (struct super_block *sb, unsigned long ino)
{
  (void) sb; (void) ino;
  return NULL;
}
static inline void clear_nlink (struct inode *inode) { (void) inode; }
static inline void iput (struct inode *inode) { (void) inode; }

struct vfsmount;
struct path { struct vfsmount *mnt; struct dentry *dentry; };
struct file { struct path f_path; void *private_data; };
struct mnt_idmap;
struct kstat;
struct seq_file;
struct fs_context;

#define ATTR_MODE (1u << 0)
#define ATTR_UID  (1u << 1)
#define ATTR_GID  (1u << 2)
struct iattr {
  unsigned int ia_valid;
  umode_t ia_mode;
  kuid_t ia_uid;
  kgid_t ia_gid;
  struct timespec64 ia_atime, ia_mtime, ia_ctime;
};

#define LOOKUP_RCU 0x0040

struct delayed_call { void (*fn) (void *); void *arg; };
static inline void set_delayed_call (struct delayed_call *c, void (*fn) (void *), void *arg)
{
  c->fn = fn;
  c->arg = arg;
}
static inline void kfree_link (void *p) { kfree (p); }

struct dir_context;
typedef bool (*filldir_t) (struct dir_context *, const char *, int, loff_t, u64, unsigned);
struct dir_context { filldir_t actor; loff_t pos; };

#define DT_DIR 4
static inline bool dir_emit (struct dir_context *ctx, const char *name, int namelen,
                             u64 ino, unsigned type)
{
  return ctx->actor (ctx, name, namelen, ctx->pos, ino, type);
}
static inline bool dir_emit_dots (struct file *file, struct dir_context *ctx)
{
  (void) file;
  if (ctx->pos == 0) {
    if (!ctx->actor (ctx, ".", 1, ctx->pos, 0, DT_DIR))
      return false;
    ctx->pos = 1;
  }
  if (ctx->pos == 1) {
    if (!ctx->actor (ctx, "..", 2, ctx->pos, 0, DT_DIR))
      return false;
    ctx->pos = 2;
  }
  return true;
}
static inline unsigned char fs_umode_to_dtype (umode_t mode)
{
  return (unsigned char) ((mode & S_IFMT) >> 12);
}
static ssize_t generic_read_dir (struct file *f, char __user *buf, size_t n, loff_t *pos)
{
  (void) f; (void) buf; (void) n; (void) pos;
  return -EISDIR;
}
static loff_t generic_file_llseek (struct file *f, loff_t off, int whence)
{
  (void) f; (void) whence;
  return off;
}

struct file_operations {
  ssize_t (*read) (struct file *, char __user *, size_t, loff_t *);
  int (*iterate_shared) (struct file *, struct dir_context *);
  int (*release) (struct inode *, struct file *);
  loff_t (*llseek) (struct file *, loff_t, int);
};
struct inode_operations {
  struct dentry *(*lookup) (struct inode *, struct dentry *, unsigned int);
  const char *(*get_link) (struct dentry *, struct inode *, struct delayed_call *);
  int (*permission) (const struct mnt_idmap *, struct inode *, int);
  int (*setattr) (const struct mnt_idmap *, struct dentry *, struct iattr *);
  int (*getattr) (const struct mnt_idmap *, const struct path *, struct kstat *,
                  u32, unsigned int);
  ssize_t (*listxattr) (struct dentry *, char *, size_t);
  struct dentry *(*mkdir) (const struct mnt_idmap *, struct inode *, struct dentry *, umode_t);
  int (*rmdir) (struct inode *, struct dentry *);
  int (*rename) (const struct mnt_idmap *, struct inode *, struct dentry *,
                 struct inode *, struct dentry *, unsigned int);
};
struct dentry_operations {
  int (*d_revalidate) (struct inode *, const struct qstr *, struct dentry *, unsigned int);
};

#endif /* KSHIM_H */
