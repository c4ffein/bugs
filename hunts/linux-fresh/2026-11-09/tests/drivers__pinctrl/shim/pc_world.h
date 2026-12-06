/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A fake kernel for the pinctrl core (drivers/pinctrl/{core,pinmux,pinconf,
** pinctrl-utils,pinconf-generic}.c), written for userspace from the kernel
** APIs' documented behaviour (no kernel code copied).
**
** Oracles built in:
**   - every allocation (kmalloc family, krealloc, kasprintf, kmemdup, devm_*,
**     bitmap, radix-tree storage) goes through pc_alloc: counted live, and the
**     pc_w.fail_at-th one (1-based; 0 = none) fails;
**   - WARN_ON counts and remembers its first site (tests assert none fired);
**   - mutexes are single-threaded checkers: locking a held mutex (a
**     self-deadlock in the kernel) or unlocking a free one is counted;
**   - kref underflow / get-from-zero, module refcount underflow, devm_kfree
**     of an unknown pointer, devm_release_action of an unknown action are
**     counted;
**   - a device's devres (memory and actions) is released by
**     pc_device_release(), LIFO like the driver core.
** The kernel's own pinctrl headers (include/linux/pinctrl/*.h and
** drivers/pinctrl/*.h) are used as they are; the shim/linux/... headers
** all land here.  CONFIG_* options are set by the including harness. */
#ifndef PC_WORLD_H
#define PC_WORLD_H

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

/* ---- types, attributes, config helpers ---- */

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef unsigned int gfp_t;
typedef uint64_t phys_addr_t;

#define GFP_KERNEL 0u
#define __init
#define __exit
#define __rcu
#define __user
#define __iomem
#define __must_check
#define __always_inline inline
#define __printf(a, b)

#define EXPORT_SYMBOL(x)      extern int pc__export_unused
#define EXPORT_SYMBOL_GPL(x)  extern int pc__export_unused
#define core_initcall(fn)     extern int pc__export_unused
#define MODULE_LICENSE(x)     extern int pc__export_unused
#define MODULE_AUTHOR(x)      extern int pc__export_unused
#define MODULE_DESCRIPTION(x) extern int pc__export_unused

/* IS_ENABLED for options defined as 1 (the Kconfig placeholder idiom) */
#define PC__ARG_PLACEHOLDER_1 0,
#define PC__take_second_arg(ignored, val, ...) val
#define PC__is_defined(x) PC___is_defined(x)
#define PC___is_defined(val) PC____is_defined(PC__ARG_PLACEHOLDER_##val)
#define PC____is_defined(arg1_or_junk) PC__take_second_arg(arg1_or_junk 1, 0)
#ifndef IS_ENABLED
#define IS_ENABLED(option) PC__is_defined(option)
#endif

#ifndef ENOENT
#define ENOENT        2
#endif
#ifndef EIO
#define EIO           5
#endif
#ifndef ENOMEM
#define ENOMEM       12
#endif
#ifndef EBUSY
#define EBUSY        16
#endif
#ifndef EEXIST
#define EEXIST       17
#endif
#ifndef ENODEV
#define ENODEV       19
#endif
#ifndef EINVAL
#define EINVAL       22
#endif
#ifndef ENOSPC
#define ENOSPC       28
#endif
#ifndef ENODATA
#define ENODATA      61
#endif
#ifndef EOVERFLOW
#define EOVERFLOW    75
#endif
#ifndef EILSEQ
#define EILSEQ       84
#endif
#define EPROBE_DEFER 517
#define ENOTSUPP     524

#define BIT(nr)          (1UL << (nr))
#define BITS_PER_LONG    64
#define BITS_TO_LONGS(n) (((n) + BITS_PER_LONG - 1) / BITS_PER_LONG)
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a)    (sizeof (a) / sizeof ((a)[0]))
#endif
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#define READ_ONCE(x)     (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define likely(x)        (x)
#define unlikely(x)      (x)

#define MAX_ERRNO 4095
static inline bool IS_ERR (const void *p)
{
  return (unsigned long) p >= (unsigned long) -MAX_ERRNO;
}
static inline bool IS_ERR_OR_NULL (const void *p) { return !p || IS_ERR (p); }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline void *ERR_PTR (long e) { return (void *) e; }
static inline void *ERR_CAST (const void *p) { return (void *) p; }

/* ---- the world's counters ---- */

struct pc_world {
  int fail_at;            /* 1-based index of the allocation that fails */
  int allocs;             /* allocations attempted so far */
  int failed_alloc;       /* which one failed (0 = none) */
  long live;              /* live allocations (kmalloc family + devm + bitmap + rtree) */
  int warns;
  const char *warn_site;
  int deadlocks, bad_unlocks;
  int kref_bad;
  int module_underflow;
  int devm_bad_free, devm_bad_action;
  int device_links;
};
static struct pc_world pc_w;

static inline void pc_world_reset (void) { memset (&pc_w, 0, sizeof pc_w); }

static inline void pc_warn (const char *site)
{
  if (!pc_w.warns)
    pc_w.warn_site = site;
  pc_w.warns++;
}

#define PC__STR2(x) #x
#define PC__STR(x)  PC__STR2(x)
#define WARN_ON(cond) ({ int pc__c = !!(cond); \
  if (pc__c) pc_warn (__FILE__ ":" PC__STR (__LINE__) ": WARN_ON(" #cond ")"); pc__c; })
#define WARN_ON_ONCE(cond) WARN_ON (cond)
#define WARN(cond, ...) WARN_ON (cond)
#define BUG_ON(cond) do { if (cond) abort (); } while (0)
#define BUG() abort ()

/* ---- printing: discarded ---- */

#define pr_err(...)   ((void) 0)
#define pr_warn(...)  ((void) 0)
#define pr_info(...)  ((void) 0)
#define pr_debug(...) ((void) 0)
#define dev_err(dev, ...)  ((void) (dev))
#define dev_warn(dev, ...) ((void) (dev))
#define dev_info(dev, ...) ((void) (dev))
#define dev_dbg(dev, ...)  ((void) (dev))
#define dev_err_probe(dev, err, ...) ({ (void) (dev); (int) (err); })

/* ---- allocation ---- */

static inline void *pc_alloc (size_t size, bool zero)
{
  void *p;
  pc_w.allocs++;
  if (pc_w.fail_at && pc_w.allocs == pc_w.fail_at) {
    pc_w.failed_alloc = pc_w.allocs;
    return NULL;
  }
  p = zero ? calloc (1, size ? size : 1) : malloc (size ? size : 1);
  if (!p)
    abort ();
  pc_w.live++;
  return p;
}

static inline void kfree (const void *p)
{
  if (!p)
    return;
  free ((void *) p);
  pc_w.live--;
}
static inline void kfree_const (const void *p) { kfree (p); }

static inline void *kmalloc (size_t size, gfp_t gfp) { (void) gfp; return pc_alloc (size, false); }
static inline void *kzalloc (size_t size, gfp_t gfp) { (void) gfp; return pc_alloc (size, true); }
static inline void *kcalloc (size_t n, size_t size, gfp_t gfp)
{
  (void) gfp;
  if (size && n > SIZE_MAX / size)
    return NULL;
  return pc_alloc (n * size, true);
}

static inline void *krealloc (const void *p, size_t size, gfp_t gfp)
{
  void *q;
  (void) gfp;
  pc_w.allocs++;
  if (pc_w.fail_at && pc_w.allocs == pc_w.fail_at) {
    pc_w.failed_alloc = pc_w.allocs;
    return NULL;           /* the old block stays valid */
  }
  q = realloc ((void *) p, size ? size : 1);
  if (!q)
    abort ();
  if (!p)
    pc_w.live++;
  return q;
}

static inline void *krealloc_array (void *p, size_t n, size_t size, gfp_t gfp)
{
  if (size && n > SIZE_MAX / size)
    return NULL;
  return krealloc (p, n * size, gfp);
}

static inline void *kmemdup (const void *src, size_t len, gfp_t gfp)
{
  void *p = kmalloc (len, gfp);
  if (p)
    memcpy (p, src, len);
  return p;
}

static inline void *kmemdup_array (const void *src, size_t n, size_t size, gfp_t gfp)
{
  if (size && n > SIZE_MAX / size)
    return NULL;
  return kmemdup (src, n * size, gfp);
}

static inline char *kstrdup (const char *s, gfp_t gfp)
{
  if (!s)
    return NULL;
  return kmemdup (s, strlen (s) + 1, gfp);
}

static inline char *kvasprintf (gfp_t gfp, const char *fmt, va_list ap)
{
  va_list aq;
  int n;
  char *p;
  va_copy (aq, ap);
  n = vsnprintf (NULL, 0, fmt, aq);
  va_end (aq);
  if (n < 0)
    return NULL;
  p = kmalloc ((size_t) n + 1, gfp);
  if (p)
    vsnprintf (p, (size_t) n + 1, fmt, ap);
  return p;
}

static inline char *kasprintf (gfp_t gfp, const char *fmt, ...)
{
  va_list ap;
  char *p;
  va_start (ap, fmt);
  p = kvasprintf (gfp, fmt, ap);
  va_end (ap);
  return p;
}

#define kmalloc_obj(P, ...)       ((typeof (P) *) kmalloc (sizeof (typeof (P)), GFP_KERNEL))
#define kzalloc_obj(P, ...)       ((typeof (P) *) kzalloc (sizeof (typeof (P)), GFP_KERNEL))
#define kmalloc_objs(P, N, ...)   ((typeof (P) *) kcalloc ((N), sizeof (typeof (P)), GFP_KERNEL))
#define kzalloc_objs(P, N, ...)   ((typeof (P) *) kcalloc ((N), sizeof (typeof (P)), GFP_KERNEL))

/* bitmaps */
static inline unsigned long *bitmap_zalloc (unsigned int nbits, gfp_t gfp)
{
  return kcalloc (BITS_TO_LONGS (nbits), sizeof (unsigned long), gfp);
}
static inline void bitmap_free (const unsigned long *b) { kfree (b); }
static inline bool test_bit (long nr, const volatile unsigned long *addr)
{
  return (addr[nr / BITS_PER_LONG] >> (nr % BITS_PER_LONG)) & 1UL;
}
static inline bool test_and_set_bit (long nr, volatile unsigned long *addr)
{
  unsigned long m = 1UL << (nr % BITS_PER_LONG);
  bool old = (addr[nr / BITS_PER_LONG] & m) != 0;
  addr[nr / BITS_PER_LONG] |= m;
  return old;
}

/* ---- cleanup.h ---- */

#define __free(name) __attribute__ ((cleanup (pc__free_##name)))
static inline void pc__free_bitmap (unsigned long **p) { if (*p) bitmap_free (*p); }
static inline void pc__free_kfree (void *p) { kfree (*(void **) p); }
#define no_free_ptr(p) ({ typeof (p) pc__nfp = (p); (p) = NULL; pc__nfp; })
#define return_ptr(p) return no_free_ptr (p)

/* ---- mutex / spinlock (single-threaded checkers) ---- */

struct mutex { int locked; };
#define DEFINE_MUTEX(name) struct mutex name = { 0 }
static inline void mutex_init (struct mutex *m) { m->locked = 0; }
static inline void mutex_destroy (struct mutex *m) { (void) m; }
static inline void mutex_lock (struct mutex *m)
{
  if (m->locked)
    pc_w.deadlocks++;      /* the kernel would hang here */
  m->locked = 1;
}
static inline void mutex_unlock (struct mutex *m)
{
  if (!m->locked)
    pc_w.bad_unlocks++;
  m->locked = 0;
}
static inline struct mutex *pc__mutex_lock_ret (struct mutex *m) { mutex_lock (m); return m; }
static inline void pc__mutex_cleanup (struct mutex **m) { if (*m) mutex_unlock (*m); }

#define PC__CAT2(a, b) a##b
#define PC__CAT(a, b)  PC__CAT2 (a, b)
#define guard(type) PC__GUARD_##type
#define PC__GUARD_mutex(m) \
  struct mutex *PC__CAT (pc__guard_, __COUNTER__) __attribute__ ((cleanup (pc__mutex_cleanup))) \
    = pc__mutex_lock_ret (m)
#define scoped_guard(type, m) \
  PC__SCOPED_##type (m, PC__CAT (pc__sg_, __COUNTER__), PC__CAT (pc__sgo_, __COUNTER__))
#define PC__SCOPED_mutex(m, v, once) \
  for (struct mutex *v __attribute__ ((cleanup (pc__mutex_cleanup))) = pc__mutex_lock_ret (m), \
       *once = (struct mutex *) 1; once; once = NULL)

typedef struct { int dummy; } spinlock_t;
#define spin_lock_init(l) ((void) (l))

/* ---- kref ---- */

struct kref { int refcount; };
static inline void kref_init (struct kref *k) { k->refcount = 1; }
static inline void kref_get (struct kref *k)
{
  if (k->refcount <= 0)
    pc_w.kref_bad++;
  k->refcount++;
}
static inline int kref_put (struct kref *k, void (*release) (struct kref *))
{
  if (k->refcount <= 0) {
    pc_w.kref_bad++;
    return 0;
  }
  if (--k->refcount == 0) {
    release (k);
    return 1;
  }
  return 0;
}

/* ---- lists ---- */

struct list_head { struct list_head *next, *prev; };
#define LIST_HEAD_INIT(name) { &(name), &(name) }
#define LIST_HEAD(name) struct list_head name = LIST_HEAD_INIT (name)
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void pc__list_add (struct list_head *n, struct list_head *prev, struct list_head *next)
{
  next->prev = n;
  n->next = next;
  n->prev = prev;
  prev->next = n;
}
static inline void list_add (struct list_head *n, struct list_head *h) { pc__list_add (n, h, h->next); }
static inline void list_add_tail (struct list_head *n, struct list_head *h) { pc__list_add (n, h->prev, h); }
static inline void list_del (struct list_head *e)
{
  e->next->prev = e->prev;
  e->prev->next = e->next;
  e->next = (struct list_head *) 0x100;   /* LIST_POISON-like: a use after del faults */
  e->prev = (struct list_head *) 0x122;
}
static inline void list_del_init (struct list_head *e)
{
  e->next->prev = e->prev;
  e->prev->next = e->next;
  INIT_LIST_HEAD (e);
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_first_entry(ptr, type, member) list_entry ((ptr)->next, type, member)
#define list_next_entry(pos, member) list_entry ((pos)->member.next, typeof (*(pos)), member)
#define list_for_each_entry(pos, head, member) \
  for (pos = list_entry ((head)->next, typeof (*pos), member); \
       &pos->member != (head); pos = list_next_entry (pos, member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_entry ((head)->next, typeof (*pos), member), \
       n = list_next_entry (pos, member); \
       &pos->member != (head); pos = n, n = list_next_entry (n, member))

/* ---- radix tree (sorted array; insert -EEXIST / -ENOMEM like the real one) ---- */

struct pc__rt_ent { unsigned long index; void *item; };
struct radix_tree_root { struct pc__rt_ent *ents; unsigned int n, cap; };
struct radix_tree_iter { unsigned long index, next_index; };
#define INIT_RADIX_TREE(root, mask) \
  do { (root)->ents = NULL; (root)->n = 0; (root)->cap = 0; (void) (mask); } while (0)
#define RADIX_TREE(name, mask) struct radix_tree_root name = { NULL, 0, 0 }

static inline int pc__rt_find (const struct radix_tree_root *r, unsigned long index)
{
  unsigned int i;
  for (i = 0; i < r->n; i++)
    if (r->ents[i].index == index)
      return (int) i;
  return -1;
}

static inline int radix_tree_insert (struct radix_tree_root *r, unsigned long index, void *item)
{
  unsigned int i;
  if (pc__rt_find (r, index) >= 0)
    return -EEXIST;
  if (r->n == r->cap) {
    unsigned int ncap = r->cap ? 2 * r->cap : 4;
    struct pc__rt_ent *ne = krealloc (r->ents, ncap * sizeof *ne, GFP_KERNEL);
    if (!ne)
      return -ENOMEM;
    r->ents = ne;
    r->cap = ncap;
  }
  for (i = r->n; i > 0 && r->ents[i - 1].index > index; i--)
    r->ents[i] = r->ents[i - 1];
  r->ents[i].index = index;
  r->ents[i].item = item;
  r->n++;
  return 0;
}

static inline void *radix_tree_lookup (const struct radix_tree_root *r, unsigned long index)
{
  int i = pc__rt_find (r, index);
  return i < 0 ? NULL : r->ents[i].item;
}

static inline void *radix_tree_delete (struct radix_tree_root *r, unsigned long index)
{
  int i = pc__rt_find (r, index);
  void *item;
  if (i < 0)
    return NULL;
  item = r->ents[i].item;
  memmove (&r->ents[i], &r->ents[i + 1], (r->n - (unsigned int) i - 1) * sizeof r->ents[0]);
  r->n--;
  if (r->n == 0) {           /* an empty tree holds no nodes */
    kfree (r->ents);
    r->ents = NULL;
    r->cap = 0;
  }
  return item;
}

static inline void **pc__rt_next (struct radix_tree_root *r, struct radix_tree_iter *it)
{
  unsigned int i;
  for (i = 0; i < r->n; i++)
    if (r->ents[i].index >= it->next_index) {
      it->index = r->ents[i].index;
      it->next_index = it->index + 1;
      return &r->ents[i].item;
    }
  return NULL;
}
#define radix_tree_for_each_slot(slot, root, iter, start) \
  for ((iter)->next_index = (start); ((slot) = pc__rt_next ((root), (iter))) != NULL; )

/* ---- modules ---- */

struct module { int refs; };
static inline bool try_module_get (struct module *m)
{
  if (m)
    m->refs++;
  return true;
}
static inline void module_put (struct module *m)
{
  if (!m)
    return;
  if (m->refs <= 0)
    pc_w.module_underflow++;
  else
    m->refs--;
}

/* ---- devices and devres ---- */

struct device_node;
struct dev_pin_info;
struct pc__devres {
  struct pc__devres *next;
  void *ptr;                        /* managed memory, or NULL for an action */
  void (*action) (void *);
  void *data;
};
struct device {
  const char *init_name;
  struct device_node *of_node;
  struct dev_pin_info *pins;
  void *driver_data;
  struct pc__devres *pc_devres;
};

static inline const char *dev_name (const struct device *dev) { return dev->init_name; }
static inline bool device_match_of_node (struct device *dev, const struct device_node *np)
{
  return dev->of_node == np;
}
static inline void *dev_get_drvdata (const struct device *d) { return d->driver_data; }
static inline void dev_set_drvdata (struct device *d, void *p) { d->driver_data = p; }

#define DL_FLAG_PM_RUNTIME          BIT (2)
#define DL_FLAG_AUTOREMOVE_CONSUMER BIT (3)
struct device_link;
static inline struct device_link *device_link_add (struct device *consumer, struct device *supplier,
                                                   u32 flags)
{
  (void) consumer; (void) supplier; (void) flags;
  pc_w.device_links++;
  return NULL;
}

static inline void pc__devres_push (struct device *dev, void *ptr, void (*action) (void *), void *data)
{
  struct pc__devres *r = malloc (sizeof *r);
  if (!r)
    abort ();
  r->ptr = ptr;
  r->action = action;
  r->data = data;
  r->next = dev->pc_devres;
  dev->pc_devres = r;
}

static inline void *devm_kmalloc (struct device *dev, size_t size, gfp_t gfp)
{
  void *p = kmalloc (size, gfp);
  if (p)
    pc__devres_push (dev, p, NULL, NULL);
  return p;
}
static inline void *devm_kzalloc (struct device *dev, size_t size, gfp_t gfp)
{
  void *p = kzalloc (size, gfp);
  if (p)
    pc__devres_push (dev, p, NULL, NULL);
  return p;
}
static inline void devm_kfree (struct device *dev, const void *p)
{
  struct pc__devres **pp;
  if (!p)
    return;
  for (pp = &dev->pc_devres; *pp; pp = &(*pp)->next)
    if ((*pp)->ptr == p) {
      struct pc__devres *r = *pp;
      *pp = r->next;
      kfree (r->ptr);
      free (r);
      return;
    }
  pc_w.devm_bad_free++;
}
static inline char *devm_kasprintf (struct device *dev, gfp_t gfp, const char *fmt, ...)
{
  va_list ap;
  char *p;
  va_start (ap, fmt);
  p = kvasprintf (gfp, fmt, ap);
  va_end (ap);
  if (p)
    pc__devres_push (dev, p, NULL, NULL);
  return p;
}
static inline const void *devm_kmemdup_const (struct device *dev, const void *src, size_t len,
                                              gfp_t gfp)
{
  void *p = devm_kmalloc (dev, len, gfp);
  if (p)
    memcpy (p, src, len);
  return p;
}
#define devm_kzalloc_obj(DEV, P, ...) \
  ((typeof (P) *) devm_kzalloc ((DEV), sizeof (typeof (P)), GFP_KERNEL))
#define devm_kzalloc_objs(DEV, P, N, ...) \
  ((typeof (P) *) devm_kzalloc ((DEV), sizeof (typeof (P)) * (N), GFP_KERNEL))

static inline int devm_add_action_or_reset (struct device *dev, void (*action) (void *), void *data)
{
  pc_w.allocs++;
  if (pc_w.fail_at && pc_w.allocs == pc_w.fail_at) {
    pc_w.failed_alloc = pc_w.allocs;
    action (data);
    return -ENOMEM;
  }
  pc__devres_push (dev, NULL, action, data);
  return 0;
}
static inline void devm_release_action (struct device *dev, void (*action) (void *), void *data)
{
  struct pc__devres **pp;
  for (pp = &dev->pc_devres; *pp; pp = &(*pp)->next)
    if (!(*pp)->ptr && (*pp)->action == action && (*pp)->data == data) {
      struct pc__devres *r = *pp;
      *pp = r->next;
      r->action (r->data);
      free (r);
      return;
    }
  pc_w.devm_bad_action++;
}

/* driver-core unbind: release everything, newest first */
static inline void pc_device_release (struct device *dev)
{
  while (dev->pc_devres) {
    struct pc__devres *r = dev->pc_devres;
    dev->pc_devres = r->next;
    if (r->ptr)
      kfree (r->ptr);
    else
      r->action (r->data);
    free (r);
  }
}

static inline int pc_devres_count (const struct device *dev)
{
  int n = 0;
  const struct pc__devres *r;
  for (r = dev->pc_devres; r; r = r->next)
    n++;
  return n;
}

/* ---- strings ---- */

static inline int match_string (const char * const *array, size_t n, const char *string)
{
  size_t i;
  for (i = 0; i < n; i++) {
    if (!array[i])
      break;
    if (!strcmp (array[i], string))
      return (int) i;
  }
  return -EINVAL;
}

/* ---- gpio ---- */

struct gpio_chip {
  const char *label;
  int base;
  u16 ngpio;
};

/* ---- seq_file / debugfs (only declared: CONFIG_DEBUG_FS is off) ---- */

struct seq_file;
struct dentry;
struct file;

/* ---- OF / fwnode (CONFIG_OF harnesses only) ---- */

#ifdef CONFIG_OF
struct fwnode_handle { int pc_dummy; };

/* A property is a name and a byte value, as in a flattened DT: strings
** are NUL-separated, cells are host-order u32 here (only this fake reads
** them). */
struct property {
  char *name;
  int length;
  void *value;
  struct property *next;
};

struct device_node {
  struct fwnode_handle fwnode;
  const char *name;
  const char *full_name;
  struct property *properties;
  struct device_node *parent, *child, *sibling;
  bool available;
};

static inline struct fwnode_handle *of_fwnode_handle (struct device_node *np)
{
  return np ? &np->fwnode : NULL;
}
static inline struct device_node *to_of_node (const struct fwnode_handle *f)
{
  return f ? container_of (f, struct device_node, fwnode) : NULL;
}

static inline struct property *of_find_property (const struct device_node *np, const char *name,
                                                 int *lenp)
{
  struct property *p;
  if (!np)
    return NULL;
  for (p = np->properties; p; p = p->next)
    if (!strcmp (p->name, name)) {
      if (lenp)
        *lenp = p->length;
      return p;
    }
  return NULL;
}

static inline int of_property_count_strings (const struct device_node *np, const char *name)
{
  /* of_property_read_string_helper (np, name, NULL, 0, 0) */
  struct property *p = of_find_property (np, name, NULL);
  const char *v, *end;
  int n = 0;
  if (!p)
    return -EINVAL;
  if (!p->value)
    return -ENODATA;
  v = p->value;
  end = v + p->length;
  while (v < end) {
    size_t l = strnlen (v, (size_t) (end - v)) + 1;
    if (v + l > end)
      return -EILSEQ;
    v += l;
    n++;
  }
  return n <= 0 ? -ENODATA : n;
}

static inline int of_property_read_string (const struct device_node *np, const char *name,
                                           const char **out)
{
  struct property *p = of_find_property (np, name, NULL);
  if (!p)
    return -EINVAL;
  if (!p->value || !p->length)
    return -ENODATA;
  if (strnlen (p->value, (size_t) p->length) >= (size_t) p->length)
    return -EILSEQ;
  *out = p->value;
  return 0;
}

static inline const char *pc__of_next_string (struct property *p, const char *cur)
{
  const char *v, *end;
  if (!p || !p->value || p->length <= 0)
    return NULL;
  v = p->value;
  end = v + p->length;
  if (!cur)
    return v;
  cur += strnlen (cur, (size_t) (end - cur)) + 1;
  return cur < end ? cur : NULL;
}
#define of_property_for_each_string(np, propname, prop, s) \
  for (prop = of_find_property ((np), (propname), NULL), s = pc__of_next_string (prop, NULL); \
       s; s = pc__of_next_string (prop, s))

static inline struct device_node *of_get_next_available_child (const struct device_node *np,
                                                               struct device_node *prev)
{
  struct device_node *c = prev ? prev->sibling : (np ? np->child : NULL);
  while (c && !c->available)
    c = c->sibling;
  return c;
}
#define for_each_available_child_of_node_scoped(parent, child) \
  for (struct device_node *child = of_get_next_available_child ((parent), NULL); child; \
       child = of_get_next_available_child ((parent), child))

/* fwnode property reads on an OF node, with of_property_read_* errors:
** missing -EINVAL, no value -ENODATA, too short -EOVERFLOW */
static inline int fwnode_property_read_u32_array (const struct fwnode_handle *f, const char *name,
                                                  u32 *val, size_t nval)
{
  struct property *p = of_find_property (to_of_node (f), name, NULL);
  if (!p)
    return -EINVAL;
  if (!val) {
    if (p->length % 4)
      return -EINVAL;
    return p->length / 4;
  }
  if (!p->value)
    return -ENODATA;
  if ((size_t) p->length < nval * 4)
    return -EOVERFLOW;
  memcpy (val, p->value, nval * 4);
  return 0;
}
static inline int fwnode_property_read_u32 (const struct fwnode_handle *f, const char *name, u32 *val)
{
  return fwnode_property_read_u32_array (f, name, val, 1);
}
static inline int fwnode_property_count_u32 (const struct fwnode_handle *f, const char *name)
{
  return fwnode_property_read_u32_array (f, name, NULL, 0);
}
static inline int fwnode_property_read_string (const struct fwnode_handle *f, const char *name,
                                               const char **out)
{
  return of_property_read_string (to_of_node (f), name, out);
}
static inline int fwnode_property_match_property_string (const struct fwnode_handle *f,
                                                         const char *name,
                                                         const char * const *array, size_t n)
{
  const char *s;
  int ret = fwnode_property_read_string (f, name, &s);
  if (ret)
    return ret;
  ret = match_string (array, n, s);
  return ret < 0 ? -ENOENT : ret;
}
#endif /* CONFIG_OF */

#endif /* PC_WORLD_H */
