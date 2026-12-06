/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Userspace stand-ins for what drivers/reset/core.c and reset-simple.c
** use.  Single-threaded; the point is bookkeeping a test can check:
**   - mutexes and srcu read sections record whether they are held, so
**     lockdep_assert_held / _not_held and self-deadlocks fail the test;
**   - guard() / scoped_guard() are real cleanup-attribute scopes;
**   - kzalloc_obj / kzalloc_flex / devres count live blocks and can be made
**     to fail at the N-th allocation (shim_alloc_fail_at);
**   - fwnode, device and module references are counted;
**   - WARN / WARN_ON count (shim_warns); a test decides whether its input
**     made a WARN legitimate;
**   - firmware is a fake: a consumer fwnode carries its "resets" list
**     (provider fwnode + args) and "reset-names".
** Never include <assert.h> here: core.c calls ops->assert. */
#ifndef RESET_SHIM_H
#define RESET_SHIM_H

#include "hegel_c.h"

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef unsigned int gfp_t;

#define CONFIG_RESET_CONTROLLER 1
#define __ARG_PLACEHOLDER_1 0,
#define __take_second_arg(__ignored, val, ...) val
#define __is_defined(x)         ___is_defined (x)
#define ___is_defined(val)      ____is_defined (__ARG_PLACEHOLDER_##val)
#define ____is_defined(arg1_or_junk) __take_second_arg (arg1_or_junk 1, 0)
#define IS_ENABLED(option) __is_defined (option)

#define __rcu
#define __iomem
#define __init
#define __must_check
#define __counted_by(x)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define THIS_MODULE ((struct module *) 0)
#define GFP_KERNEL 0x1u
#define BIT(nr) (1UL << (nr))
#define BITS_PER_BYTE 8
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define container_of(ptr, type, member) ((type *) ((char *) (ptr) - offsetof (type, member)))

#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif
#ifndef EPROBE_DEFER
#define EPROBE_DEFER 517
#endif

/* ---- failure reporting ---- */
static int shim_warns;
static const char * shim_last_warn_file;
static int shim_last_warn_line;
static inline void shim_warn (const char * file, int line)
{
  shim_warns++;
  shim_last_warn_file = file;
  shim_last_warn_line = line;
}
#define WARN_ON(cond) ({ int __w = !!(cond); if (__w) shim_warn (__FILE__, __LINE__); __w; })
#define WARN(cond, ...) ({ int __w = !!(cond); if (__w) shim_warn (__FILE__, __LINE__); __w; })
#define pr_err(...)  ((void) 0)
#define pr_warn(...) ((void) 0)

/* ---- errors ---- */
#define MAX_ERRNO 4095
#define ERR_PTR(e) ((void *) (long) (e))
#define PTR_ERR(p) ((long) (p))
#define IS_ERR_VALUE(x) ((unsigned long) (x) >= (unsigned long) -MAX_ERRNO)
#define IS_ERR(p) IS_ERR_VALUE ((unsigned long) (p))
#define IS_ERR_OR_NULL(p) (!(p) || IS_ERR (p))

/* ---- memory ---- */
static int shim_live_allocs;
static int shim_alloc_seq;
static int shim_alloc_fail_at = -1;
static inline void * shim_zalloc (size_t n)
{
  if (shim_alloc_seq++ == shim_alloc_fail_at)
    return NULL;
  void * p = calloc (1, n);
  if (p)
    shim_live_allocs++;
  return p;
}
static inline void shim_kfree (const void * p)
{
  if (p) {
    shim_live_allocs--;
    free ((void *) p);
  }
}
#define kzalloc_obj(P, ...) shim_zalloc (sizeof (P))
#define kzalloc_flex(P, FAM, COUNT, ...) \
  shim_zalloc (sizeof (P) + sizeof ((P).FAM[0]) * (size_t) (COUNT))
#define kfree(p) shim_kfree (p)

/* ---- atomics ---- */
typedef struct { int counter; } atomic_t;
#define atomic_read(v)       ((v)->counter)
#define atomic_set(v, i)     ((v)->counter = (i))
#define atomic_inc_return(v) (++(v)->counter)
#define atomic_dec_return(v) (--(v)->counter)
#define atomic_dec(v)        ((void) (--(v)->counter))

/* ---- kref ---- */
struct kref { int refcount; };
#define kref_init(k) ((k)->refcount = 1)
#define kref_get(k)  ((void) ((k)->refcount++))
static inline int kref_put (struct kref * k, void (*release) (struct kref *))
{
  if (k->refcount <= 0)
    hegel_fail ("kref_put on a kref already at zero");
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
static inline void INIT_LIST_HEAD (struct list_head * l) { l->next = l; l->prev = l; }
static inline void list_add (struct list_head * n, struct list_head * h)
{
  n->next = h->next;
  n->prev = h;
  h->next->prev = n;
  h->next = n;
}
static inline void list_del (struct list_head * e)
{
  e->prev->next = e->next;
  e->next->prev = e->prev;
  e->next = (struct list_head *) 0x100;   /* LIST_POISON1 */
  e->prev = (struct list_head *) 0x122;   /* LIST_POISON2 */
}
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_first_entry(ptr, type, member) list_entry ((ptr)->next, type, member)
#define list_next_entry(pos, member) list_entry ((pos)->member.next, __typeof__ (*(pos)), member)
#define list_entry_is_head(pos, head, member) (&(pos)->member == (head))
#define list_for_each_entry(pos, head, member) \
  for (pos = list_first_entry (head, __typeof__ (*pos), member); \
       !list_entry_is_head (pos, head, member); pos = list_next_entry (pos, member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_first_entry (head, __typeof__ (*pos), member), \
       n = list_next_entry (pos, member); \
       !list_entry_is_head (pos, head, member); pos = n, n = list_next_entry (n, member))
static inline int shim_list_len (const struct list_head * h)
{
  int n = 0;
  for (const struct list_head * p = h->next; p != h; p = p->next)
    n++;
  return n;
}

/* ---- locks ---- */
struct mutex { int held; };
#define DEFINE_MUTEX(x) struct mutex x = { 0 }
#define mutex_init(m)    ((m)->held = 0)
static inline void mutex_lock (struct mutex * m)
{
  if (m->held)
    hegel_fail ("mutex_lock of a mutex this thread already holds (self-deadlock)");
  m->held = 1;
}
static inline void mutex_unlock (struct mutex * m)
{
  if (!m->held)
    hegel_fail ("mutex_unlock of a mutex that is not held");
  m->held = 0;
}
static inline void mutex_destroy (struct mutex * m)
{
  if (m->held)
    hegel_fail ("mutex_destroy of a held mutex");
}

struct srcu_struct { int held; int inited; };
static inline int init_srcu_struct (struct srcu_struct * s) { s->held = 0; s->inited = 1; return 0; }
static inline void cleanup_srcu_struct (struct srcu_struct * s)
{
  if (s->held)
    hegel_fail ("cleanup_srcu_struct inside a read section");
  s->inited = 0;
}
static inline void synchronize_srcu (struct srcu_struct * s)
{
  if (s->held)
    hegel_fail ("synchronize_srcu inside its own read section (deadlock)");
}
static inline void srcu_read_lock (struct srcu_struct * s)
{
  if (!s->inited)
    hegel_fail ("srcu_read_lock on an uninitialised srcu_struct");
  s->held++;
}
static inline void srcu_read_unlock (struct srcu_struct * s) { s->held--; }
#define srcu_dereference(p, s) (p)
#define rcu_assign_pointer(p, v) ((p) = (v))
#define rcu_replace_pointer(rcu_ptr, ptr, c) \
  ({ __typeof__ (rcu_ptr) __old = (rcu_ptr); (rcu_ptr) = (ptr); __old; })

#define lockdep_assert_held(l) \
  do { if (!(l)->held) hegel_fail ("lockdep_assert_held failed: " #l " not held"); } while (0)
#define lockdep_assert_not_held(l) \
  do { if ((l)->held) hegel_fail ("lockdep_assert_not_held failed: " #l " held"); } while (0)

typedef int spinlock_t;
#define spin_lock_init(l) (*(l) = 0)
#define spin_lock_irqsave(l, f)      do { (void) (l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void) (l); (void) (f); } while (0)

/* ---- cleanup.h ---- */
#define __PASTE2(a, b) a##b
#define __PASTE(a, b) __PASTE2 (a, b)
#define __UNIQUE_ID(p) __PASTE (__PASTE (__unique_, p), __COUNTER__)

typedef struct mutex * class_mutex_t;
static inline class_mutex_t class_mutex_constructor (struct mutex * m) { mutex_lock (m); return m; }
static inline void class_mutex_destructor (class_mutex_t * p) { if (*p) mutex_unlock (*p); }
typedef struct srcu_struct * class_srcu_t;
static inline class_srcu_t class_srcu_constructor (struct srcu_struct * s) { srcu_read_lock (s); return s; }
static inline void class_srcu_destructor (class_srcu_t * p) { if (*p) srcu_read_unlock (*p); }

#define guard(_name) \
  class_##_name##_t __UNIQUE_ID (guard) __attribute__ ((cleanup (class_##_name##_destructor))) = \
    class_##_name##_constructor
#define scoped_guard(_name, ...) \
  for (class_##_name##_t scope __attribute__ ((cleanup (class_##_name##_destructor))) = \
         class_##_name##_constructor (__VA_ARGS__), *done = NULL; \
       !done; done = (void *) 1)
#define __free(_name) __attribute__ ((cleanup (__free_##_name)))

/* ---- module ---- */
struct module { int unused; };
static bool shim_module_get_ok = true;
static int  shim_module_refs;
static inline bool try_module_get (struct module * m)
{
  (void) m;
  if (!shim_module_get_ok)
    return false;
  shim_module_refs++;
  return true;
}
static inline void module_put (struct module * m) { (void) m; shim_module_refs--; }

/* ---- firmware nodes (fake) ---- */
#define NR_FWNODE_REFERENCE_ARGS 16
struct fwnode_handle;
struct fwnode_reference_args {
  struct fwnode_handle * fwnode;
  unsigned int nargs;
  u64 args[NR_FWNODE_REFERENCE_ARGS];
};
#define SHIM_MAX_REFS 16
struct shim_fw_ref {
  struct fwnode_handle * prov;
  unsigned int nargs;
  u64 args[4];
};
struct fwnode_handle {
  const char * name;
  int refs;
  int nres;                                /* "resets" entries */
  struct shim_fw_ref res[SHIM_MAX_REFS];
  int nnames;                              /* "reset-names" entries */
  const char * names[SHIM_MAX_REFS];
};
static int shim_fwnode_gets;
static inline struct fwnode_handle * fwnode_handle_get (struct fwnode_handle * f)
{
  if (f) { f->refs++; shim_fwnode_gets++; }
  return f;
}
static inline void fwnode_handle_put (struct fwnode_handle * f)
{
  if (f) {
    if (f->refs <= 0)
      hegel_fail ("fwnode_handle_put without a matching get");
    f->refs--;
  }
}
static inline const char * fwnode_get_name (const struct fwnode_handle * f) { return f ? f->name : NULL; }
static inline int fwnode_property_get_reference_args (const struct fwnode_handle * f,
                                                      const char * prop, const char * nargs_prop,
                                                      unsigned int nargs, unsigned int index,
                                                      struct fwnode_reference_args * args)
{
  (void) nargs_prop; (void) nargs;
  if (!f)
    return -EINVAL;
  if (strcmp (prop, "resets") != 0)
    return -ENOENT;
  if (index >= (unsigned int) f->nres)
    return -ENOENT;
  const struct shim_fw_ref * r = &f->res[index];
  memset (args, 0, sizeof *args);
  args->fwnode = fwnode_handle_get (r->prov);
  args->nargs = r->nargs;
  for (unsigned int i = 0; i < r->nargs && i < 4; i++)
    args->args[i] = r->args[i];
  return 0;
}
static inline int fwnode_property_match_string (const struct fwnode_handle * f, const char * prop,
                                                const char * s)
{
  if (strcmp (prop, "reset-names") != 0)
    return -EINVAL;
  if (f->nnames == 0)
    return -EINVAL;
  for (int i = 0; i < f->nnames; i++)
    if (f->names[i] && strcmp (f->names[i], s) == 0)
      return i;
  return -ENODATA;
}

/* ---- devices and devres ---- */
struct shim_devres;
struct device {
  const char * name;
  struct fwnode_handle * fwnode;
  struct device_node * of_node;
  int refs;
  void * platform_data;
  struct device * parent;
  void (*release) (struct device *);
  const char * compatible;
  struct shim_devres * devres;
};
typedef void (*dr_release_t) (struct device *, void *);
struct shim_devres {
  struct shim_devres * next;
  dr_release_t release;
  long long data[];            /* max-aligned payload */
};
static inline void * devres_alloc (dr_release_t release, size_t size, gfp_t gfp)
{
  (void) gfp;
  struct shim_devres * d = shim_zalloc (sizeof *d + size);
  if (!d)
    return NULL;
  d->release = release;
  return d->data;
}
static inline struct shim_devres * shim_devres_of (void * res)
{
  return container_of (res, struct shim_devres, data);
}
static inline void devres_free (void * res) { if (res) shim_kfree (shim_devres_of (res)); }
static inline void devres_add (struct device * dev, void * res)
{
  struct shim_devres * d = shim_devres_of (res);
  d->next = dev->devres;
  dev->devres = d;
}
/* driver detach: run devres releases, newest first */
static inline void shim_devres_release_all (struct device * dev)
{
  while (dev->devres) {
    struct shim_devres * d = dev->devres;
    dev->devres = d->next;
    d->release (dev, d->data);
    shim_kfree (d);
  }
}
static int shim_device_refs;
static inline struct device * get_device (struct device * d)
{
  if (d) { d->refs++; shim_device_refs++; }
  return d;
}
static inline void put_device (struct device * d)
{
  if (d) {
    if (d->refs <= 0)
      hegel_fail ("put_device without a matching get");
    d->refs--;
    shim_device_refs--;
  }
}
static inline const char * dev_name (const struct device * d) { return d->name ? d->name : "?"; }
static inline struct fwnode_handle * dev_fwnode (const struct device * d) { return d ? d->fwnode : NULL; }
static inline void * dev_get_platdata (const struct device * d) { return d->platform_data; }
static inline bool device_is_compatible (const struct device * d, const char * c)
{
  return d->compatible && strcmp (d->compatible, c) == 0;
}
static inline void device_set_node (struct device * d, struct fwnode_handle * f) { d->fwnode = f; }
static inline struct device * get_dev_from_fwnode (struct fwnode_handle * f) { (void) f; return NULL; }
#define DL_FLAG_AUTOREMOVE_CONSUMER 1u
static inline void * device_link_add (struct device * c, struct device * s, u32 flags)
{
  (void) c; (void) s; (void) flags;
  return NULL;
}

/* ---- OF (unused: no of_node anywhere) ---- */
struct device_node { struct fwnode_handle fwnode; };
struct of_phandle_args { struct device_node * np; int args_count; u32 args[16]; };
#define of_fwnode_handle(np) (&(np)->fwnode)
static inline bool is_of_node (const struct fwnode_handle * f) { (void) f; return false; }
static inline struct device_node * to_of_node (const struct fwnode_handle * f) { (void) f; return NULL; }
static inline int of_parse_phandle_with_args (const struct device_node * np, const char * a,
                                              const char * b, int i, struct of_phandle_args * o)
{
  (void) np; (void) a; (void) b; (void) i; (void) o;
  return -ENOENT;
}
static inline void of_node_put (struct device_node * np) { (void) np; }

/* ---- IDA, auxiliary bus, GPIO, software nodes (reset-gpio path; CONFIG_RESET_GPIO off) ---- */
struct ida { int next; };
#define DEFINE_IDA(x) struct ida x = { 0 }
static inline int ida_alloc (struct ida * ida, gfp_t g) { (void) g; return ida->next++; }
static inline void ida_free (struct ida * ida, int id) { (void) ida; (void) id; }

struct auxiliary_device { struct device dev; const char * name; u32 id; };
static inline int auxiliary_device_init (struct auxiliary_device * a) { (void) a; return 0; }
static inline int __auxiliary_device_add (struct auxiliary_device * a, const char * m)
{
  (void) a; (void) m;
  return -ENODEV;
}
static inline void auxiliary_device_uninit (struct auxiliary_device * a) { (void) a; }

struct gpio_device { struct device dev; };
#define GPIO_ACTIVE_LOW  1u
#define GPIO_PERSISTENT  0u
static inline struct gpio_device * gpio_device_find_by_fwnode (const struct fwnode_handle * f)
{
  (void) f;
  return NULL;
}
static inline void __free_gpio_device_put (struct gpio_device ** p) { (void) p; }
static inline struct device * gpio_device_to_device (struct gpio_device * g) { return &g->dev; }

struct property_entry { const char * name; };
#define PROPERTY_ENTRY_STRING(n, v) ((struct property_entry) { .name = (n) })
#define PROPERTY_ENTRY_GPIO(n, f, o, fl) ((struct property_entry) { .name = (n) })
static inline struct fwnode_handle * fwnode_create_software_node (const struct property_entry * p,
                                                                  const struct fwnode_handle * parent)
{
  (void) p; (void) parent;
  return ERR_PTR (-ENOMEM);
}
static inline void fwnode_remove_software_node (struct fwnode_handle * f) { (void) f; }

/* ---- I/O and platform (reset-simple.c) ---- */
#define readl(a)     (*(volatile u32 *) (a))
#define writel(v, a) (*(volatile u32 *) (a) = (v))
#define usleep_range(a, b) do { (void) (a); (void) (b); } while (0)
struct resource { unsigned long start, end; };
static inline unsigned long resource_size (const struct resource * r) { return r->end - r->start + 1; }
struct of_device_id { char compatible[128]; const void * data; };
struct platform_device { struct device dev; };
struct platform_driver {
  int (*probe) (struct platform_device *);
  struct { const char * name; const struct of_device_id * of_match_table; } driver;
};
#define builtin_platform_driver(drv) \
  static const struct platform_driver * const shim_builtin_##drv __attribute__ ((unused)) = &drv

/* probe-time hooks a test fills in */
static const void *    shim_match_data;
static void *          shim_membase;
static struct resource shim_res;
static inline const void * of_device_get_match_data (const struct device * d)
{
  (void) d;
  return shim_match_data;
}
static inline void __iomem * devm_platform_get_and_ioremap_resource (struct platform_device * p,
                                                                     unsigned int i,
                                                                     struct resource ** r)
{
  (void) p; (void) i;
  if (r) *r = &shim_res;
  return shim_membase;
}
static inline void shim_devm_noop_release (struct device * d, void * r) { (void) d; (void) r; }
static inline void * shim_devm_zalloc (struct device * dev, size_t size)
{
  void * p = devres_alloc (shim_devm_noop_release, size, GFP_KERNEL);
  if (p)
    devres_add (dev, p);
  return p;
}
#define devm_kzalloc_obj(dev, P, ...) shim_devm_zalloc ((dev), sizeof (P))

#endif /* RESET_SHIM_H */
