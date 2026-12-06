/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the kernel APIs drivers/fwctl/main.c uses
** (H24).  Written from the APIs' documented behaviour, no kernel code copied.
** Everything the tests observe is instrumented: allocations are counted,
** locks track their state (a recursive lock or an unlock of an unheld lock
** fails the test), device refcounts call the class release at zero, the IDA
** rejects freeing an id it never handed out, and "user memory" is plain
** memory (copy_*_user are memcpy, with an optional fault address range). */
#ifndef H24_KSHIM_H
#define H24_KSHIM_H

#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <linux/types.h>   /* system uapi: __u32, __aligned_u64 */
#include <linux/ioctl.h>   /* system uapi: _IO, _IOC_NR */

#include "hegel_c.h"

/* ---- basic types / attributes ---- */
typedef __u8 u8;
typedef __u16 u16;
typedef __u32 u32;
typedef __u64 u64;
typedef __s32 s32;
typedef __s64 s64;
typedef unsigned short umode_t;
typedef unsigned int gfp_t;

#define __user
#define __force
#define __must_check
#define __init
#define __exit
#define __always_inline inline
#define fallthrough __attribute__((__fallthrough__))
#define likely(x) (x)
#define unlikely(x) (x)

#define ENOIOCTLCMD 515

#undef static_assert
#define __h_static_assert(expr, msg, ...) _Static_assert (expr, msg)
#define static_assert(expr, ...) __h_static_assert (expr, ##__VA_ARGS__, #expr)
#define __same_type(a, b) __builtin_types_compatible_p (typeof (a), typeof (b))
#define BUILD_BUG_ON_ZERO(e) (0 * sizeof (char[1 - 2 * !!(e)]))
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define offsetofend(T, m) (offsetof (T, m) + sizeof (((T *) 0)->m))
#define container_of(ptr, type, member) ((type *) ((char *) (ptr) - offsetof (type, member)))

#define min(a, b) ({ __auto_type _ha = (a); __auto_type _hb = (b); _ha < _hb ? _ha : _hb; })
#define max(a, b) ({ __auto_type _ha = (a); __auto_type _hb = (b); _ha > _hb ? _ha : _hb; })
#define min_t(t, a, b) ({ t _ha = (a); t _hb = (b); _ha < _hb ? _ha : _hb; })

#define SZ_2M 0x00200000

#define MINORBITS 20
#define MKDEV(ma, mi) (((dev_t) (ma) << MINORBITS) | (mi))

/* ---- error pointers ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *) e; }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline bool IS_ERR (const void *p) { return (unsigned long) p >= (unsigned long) -MAX_ERRNO; }
static inline bool IS_ERR_OR_NULL (const void *p) { return !p || IS_ERR (p); }

/* ---- allocation, counted ---- */
#define GFP_KERNEL 0u
#define GFP_KERNEL_ACCOUNT 1u
static long h_live_allocs;
static int h_fail_alloc_at = -1; /* fail the Nth allocation (0-based), -1 never */
static int h_alloc_seq;

static inline void *h_alloc (size_t n)
{
  void *p;
  if (h_fail_alloc_at >= 0 && h_alloc_seq++ == h_fail_alloc_at)
    return NULL;
  p = calloc (1, n ? n : 1);
  if (p)
    h_live_allocs++;
  return p;
}
static inline void h_free (const void *p)
{
  if (!p)
    return;
  if (IS_ERR (p)) {
    hegel_fail ("kfree/kvfree of an ERR_PTR");
    return;
  }
  h_live_allocs--;
  free ((void *) p);
}
#define kmalloc(n, g) h_alloc (n)
#define kzalloc(n, g) h_alloc (n)
#define kvmalloc(n, g) h_alloc (n)
#define kvzalloc(n, g) h_alloc (n)
#define kfree(p) h_free (p)
#define kvfree(p) h_free (p)
static inline char *kasprintf (gfp_t g, const char *fmt, ...)
{
  va_list ap;
  char *s = NULL;
  int n;
  (void) g;
  va_start (ap, fmt);
  n = vasprintf (&s, fmt, ap);
  va_end (ap);
  if (n < 0)
    return NULL;
  h_live_allocs++;
  return s;
}

/* ---- cleanup.h ---- */
#define __cleanup(f) __attribute__((__cleanup__(f)))
#define DEFINE_FREE(_name, _type, _free) \
  static inline void __free_##_name (void *p) { _type _T = *(_type *) p; _free; }
#define __free(_name) __cleanup (__free_##_name)
#define no_free_ptr(p) ({ __auto_type __h_nfp = (p); (p) = NULL; __h_nfp; })
#define return_ptr(p) return no_free_ptr (p)
DEFINE_FREE (kfree, void *, if (!IS_ERR_OR_NULL (_T)) kfree (_T))
DEFINE_FREE (kvfree, void *, if (!IS_ERR_OR_NULL (_T)) kvfree (_T))

/* ---- locks, state-tracked ---- */
struct mutex { int held; int inited; };
struct rw_semaphore { int readers; int writer; int inited; };

static inline void mutex_init (struct mutex *m) { m->held = 0; m->inited = 1; }
static inline void mutex_destroy (struct mutex *m)
{
  if (m->held)
    hegel_fail ("mutex_destroy of a held mutex");
  m->inited = 0;
}
static inline void mutex_lock (struct mutex *m)
{
  if (!m->inited) hegel_fail ("mutex_lock on an uninitialised mutex");
  if (m->held) hegel_fail ("mutex_lock: already held (self-deadlock)");
  m->held = 1;
}
static inline void mutex_unlock (struct mutex *m)
{
  if (!m->held) hegel_fail ("mutex_unlock of an unheld mutex");
  m->held = 0;
}
static inline void init_rwsem (struct rw_semaphore *s)
{
  s->readers = s->writer = 0;
  s->inited = 1;
}
static inline void down_read (struct rw_semaphore *s)
{
  if (!s->inited) hegel_fail ("down_read on an uninitialised rwsem");
  if (s->writer) hegel_fail ("down_read while write-held (self-deadlock)");
  s->readers++;
}
static inline void up_read (struct rw_semaphore *s)
{
  if (s->readers <= 0) hegel_fail ("up_read without reader");
  s->readers--;
}
static inline void down_write (struct rw_semaphore *s)
{
  if (!s->inited) hegel_fail ("down_write on an uninitialised rwsem");
  if (s->writer || s->readers) hegel_fail ("down_write while held (self-deadlock)");
  s->writer = 1;
}
static inline void up_write (struct rw_semaphore *s)
{
  if (!s->writer) hegel_fail ("up_write without writer");
  s->writer = 0;
}
#define lockdep_assert_held(m) \
  do { if (!(m)->held) hegel_fail ("lockdep_assert_held: lock not held"); } while (0)

typedef struct { void *lock; } h_guard_t;
static inline h_guard_t h_guard_lock_mutex (struct mutex *m) { mutex_lock (m); return (h_guard_t) { m }; }
static inline void h_guard_unlock_mutex (h_guard_t *g) { if (g->lock) mutex_unlock (g->lock); }
static inline h_guard_t h_guard_lock_rwsem_read (struct rw_semaphore *s) { down_read (s); return (h_guard_t) { s }; }
static inline void h_guard_unlock_rwsem_read (h_guard_t *g) { if (g->lock) up_read (g->lock); }
static inline h_guard_t h_guard_lock_rwsem_write (struct rw_semaphore *s) { down_write (s); return (h_guard_t) { s }; }
static inline void h_guard_unlock_rwsem_write (h_guard_t *g) { if (g->lock) up_write (g->lock); }

#define H_CAT2(a, b) a##b
#define H_CAT(a, b) H_CAT2 (a, b)
#define guard(_name) \
  h_guard_t H_CAT (h_guard_, __COUNTER__) __cleanup (h_guard_unlock_##_name) = h_guard_lock_##_name
#define scoped_guard(_name, ...) \
  for (h_guard_t h_sg __cleanup (h_guard_unlock_##_name) = h_guard_lock_##_name (__VA_ARGS__), \
       *h_sg_done = NULL; !h_sg_done; h_sg_done = (h_guard_t *) 1)

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD (struct list_head *h) { h->next = h->prev = h; }
static inline void list_add_tail (struct list_head *n, struct list_head *h)
{
  n->prev = h->prev;
  n->next = h;
  h->prev->next = n;
  h->prev = n;
}
static inline void list_del (struct list_head *e)
{
  e->prev->next = e->next;
  e->next->prev = e->prev;
  e->next = e->prev = NULL; /* poison: a second list_del crashes */
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_first_entry_or_null(head, type, member) \
  (list_empty (head) ? NULL : container_of ((head)->next, type, member))

/* ---- bitops ---- */
static inline int test_and_set_bit (long nr, unsigned long *addr)
{
  unsigned long m = 1UL << nr;
  int old = (*addr & m) != 0;
  *addr |= m;
  return old;
}

/* ---- capability / task / taint / printing ---- */
#define CAP_SYS_RAWIO 17
static int h_capable_rawio;
static inline bool capable (int cap) { return cap == CAP_SYS_RAWIO ? h_capable_rawio : false; }
struct task_struct { char comm[16]; int pid; };
static struct task_struct h_task = { "hegel", 1 };
#define current (&h_task)
static inline int task_pid_nr (struct task_struct *t) { return t->pid; }
#define TAINT_FWCTL 20
#define LOCKDEP_STILL_OK 1
static int h_taints, h_dev_warns;
static inline void add_taint (int flag, int lockdep) { (void) flag; (void) lockdep; h_taints++; }

/* ---- IDA ---- */
struct ida { unsigned char used[4096]; };
#define DEFINE_IDA(name) struct ida name = { { 0 } }
static inline int ida_alloc_max (struct ida *ida, unsigned int max, gfp_t g)
{
  (void) g;
  for (unsigned int i = 0; i <= max && i < sizeof ida->used; i++)
    if (!ida->used[i]) {
      ida->used[i] = 1;
      return (int) i;
    }
  return -ENOSPC;
}
static inline void ida_free (struct ida *ida, unsigned int id)
{
  if (id >= sizeof ida->used || !ida->used[id]) {
    hegel_fail ("ida_free of an id that is not allocated");
    return;
  }
  ida->used[id] = 0;
}

/* ---- device model ---- */
struct module;
#define THIS_MODULE ((struct module *) 0)
struct device;
struct class {
  const char *name;
  void (*dev_release) (struct device *dev);
  char *(*devnode) (const struct device *dev, umode_t *mode);
};
struct device {
  dev_t devt;
  const struct class *class;
  struct device *parent;
  int refcount;
  int added;
  char *name;
};
static int h_device_releases;
static inline void device_initialize (struct device *d) { d->refcount = 1; }
static inline struct device *get_device (struct device *d)
{
  if (d) {
    if (d->refcount <= 0) hegel_fail ("get_device on a released device");
    d->refcount++;
  }
  return d;
}
static inline void put_device (struct device *d)
{
  if (!d) return;
  if (d->refcount <= 0) {
    hegel_fail ("put_device: refcount underflow");
    return;
  }
  if (--d->refcount == 0) {
    free (d->name);
    d->name = NULL;
    h_device_releases++;
    d->class->dev_release (d);
  }
}
static inline int dev_set_name (struct device *d, const char *fmt, ...)
{
  va_list ap;
  int n;
  va_start (ap, fmt);
  free (d->name);
  n = vasprintf (&d->name, fmt, ap);
  va_end (ap);
  return n < 0 ? -ENOMEM : 0;
}
static inline const char *dev_name (const struct device *d) { return d->name; }
#define dev_warn(dev, ...) ((void) (dev), h_dev_warns++)
static inline int class_register (struct class *c) { (void) c; return 0; }
static inline void class_unregister (struct class *c) { (void) c; }
static inline int alloc_chrdev_region (dev_t *d, unsigned b, unsigned n, const char *name)
{
  (void) b; (void) n; (void) name;
  *d = MKDEV (240, 0);
  return 0;
}
static inline void unregister_chrdev_region (dev_t d, unsigned n) { (void) d; (void) n; }

/* ---- chardev / files ---- */
struct inode;
struct file;
struct file_operations {
  struct module *owner;
  int (*open) (struct inode *, struct file *);
  int (*release) (struct inode *, struct file *);
  long (*unlocked_ioctl) (struct file *, unsigned int, unsigned long);
};
struct cdev { struct module *owner; const struct file_operations *ops; int added; };
struct inode { struct cdev *i_cdev; };
struct file { void *private_data; };
static int h_cdev_add_ret;
static inline void cdev_init (struct cdev *c, const struct file_operations *f)
{
  memset (c, 0, sizeof *c);
  c->ops = f;
}
static inline int cdev_device_add (struct cdev *c, struct device *d)
{
  if (h_cdev_add_ret)
    return h_cdev_add_ret;
  c->added = d->added = 1;
  return 0;
}
static inline void cdev_device_del (struct cdev *c, struct device *d) { c->added = d->added = 0; }

/* ---- user memory ---- */
/* Accesses touching [h_fault_lo, h_fault_hi) fault (-EFAULT), as an unmapped
** user page would. */
static uintptr_t h_fault_lo, h_fault_hi;
static inline int h_faults (const void *p, size_t n)
{
  uintptr_t a = (uintptr_t) p;
  return n && h_fault_hi > h_fault_lo && a < h_fault_hi && a + n > h_fault_lo;
}
static inline unsigned long copy_to_user (void __user *to, const void *from, unsigned long n)
{
  if (h_faults (to, n)) return n;
  if (n) memcpy (to, from, n);
  return 0;
}
static inline unsigned long copy_from_user (void *to, const void __user *from, unsigned long n)
{
  if (h_faults (from, n)) return n;
  if (n) memcpy (to, from, n);
  return 0;
}
static inline unsigned long clear_user (void __user *to, unsigned long n)
{
  if (h_faults (to, n)) return n;
  if (n) memset (to, 0, n);
  return 0;
}
#define get_user(x, ptr) \
  ({ int _hr = 0; if (h_faults ((ptr), sizeof (*(ptr)))) _hr = -EFAULT; else (x) = *(ptr); _hr; })
#define u64_to_user_ptr(x) ((void __user *) (uintptr_t) (u64) (x))

/* copy_struct_from_user, per its kernel-doc: usize < ksize zero-fills the
** tail; usize > ksize requires the extra user bytes to be zero (-E2BIG). */
static inline int copy_struct_from_user (void *dst, size_t ksize, const void __user *src,
                                         size_t usize)
{
  size_t size = usize < ksize ? usize : ksize;
  if (usize < ksize) {
    memset ((char *) dst + size, 0, ksize - size);
  } else if (usize > ksize) {
    const unsigned char *s = src;
    if (h_faults (s + ksize, usize - ksize)) return -EFAULT;
    for (size_t i = ksize; i < usize; i++)
      if (s[i]) return -E2BIG;
  }
  if (copy_from_user (dst, src, size)) return -EFAULT;
  return 0;
}

/* ---- module glue ---- */
#define EXPORT_SYMBOL_NS_GPL(s, ns)
#define MODULE_DESCRIPTION(s)
#define MODULE_LICENSE(s)
#define subsys_initcall(fn) static int (*h_initcall_##fn) (void) __attribute__((unused)) = fn
#define module_exit(fn) static void (*h_exitcall_##fn) (void) __attribute__((unused)) = fn

#endif /* H24_KSHIM_H */
