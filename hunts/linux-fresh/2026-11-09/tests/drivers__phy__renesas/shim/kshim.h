/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Userspace stand-ins for the kernel APIs the drivers/phy/renesas drivers use.
** Every <linux/...> header the drivers include is a one-line wrapper around
** this file, so each test is ONE translation unit:
**
**   #include "hegel_c.h"
**   #include "<kernel>/drivers/phy/renesas/<driver>.c"     (via KSRC path)
**
** What is simulated (enough for the drivers' logic, nothing more):
**   - MMIO: one region (sim.buf, sim.size) that readl/writel/readw/writew/
**     ioread32/iowrite32 address; an access outside it fails the test.
**     Optional "banked" mode (r8a779f0 SERDES: a bank-select register per
**     0x400 window): registers are then keyed by (offset, selected bank).
**     Every access is logged.
**   - polls (readl_poll_timeout*): evaluate the condition on the stored
**     value, or, when sim.poll_hook is set, ask the test for the outcome.
**   - device / device tree nodes / platform device, phy core objects,
**     clocks, regulators, resets, runtime PM counters, extcon, work items,
**     wait queues (single thread: a wait returns its condition), spinlocks
**     (a held counter, so tests can check lock balance).
** Nothing here is kernel code; semantics follow the kernel-doc of each API.
*/
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <sys/types.h>
#include "hegel_c.h"

#define SIM_UNUSED __attribute__((unused))

/* The shims allocate driver objects with calloc and never free them (each
** case is a forked child): leak reports would be noise.  UB is a finding. */
__attribute__((used)) const char * __asan_default_options (void)
{ return "detect_leaks=0"; }
__attribute__((used)) const char * __ubsan_default_options (void)
{ return "halt_on_error=1:print_stacktrace=1"; }

/* ---- types / compiler ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

#define __iomem
#define __must_check
#define __always_inline inline
#ifndef likely
#define likely(x)   (x)
#define unlikely(x) (x)
#endif

#ifndef EPROBE_DEFER
#define EPROBE_DEFER 517
#endif
#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif

#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

/* ---- bits / bitfield ---- */
#define BIT(n)            (1UL << (n))
#define BIT_ULL(n)        (1ULL << (n))
#define GENMASK(h, l)     (((~0UL) << (l)) & (~0UL >> (63 - (h))))
#define GENMASK_ULL(h, l) (((~0ULL) << (l)) & (~0ULL >> (63 - (h))))
#define __bf_shf(x)       (__builtin_ctzll ((unsigned long long) (x)))
#define FIELD_PREP(mask, val)  ((((typeof (mask)) (val)) << __bf_shf (mask)) & (mask))
#define FIELD_PREP_CONST(mask, val) FIELD_PREP (mask, val)
#define FIELD_GET(mask, reg)   ((typeof (mask)) (((reg) & (mask)) >> __bf_shf (mask)))
#define FIELD_MODIFY(mask, reg_p, val) \
  ({ *(reg_p) &= ~(mask); \
     *(reg_p) |= ((((typeof (mask)) (val)) << __bf_shf (mask)) & (mask)); })

/* ---- err.h ---- */
#define MAX_ERRNO 4095
static inline void * ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void * ptr) { return (long) ptr; }
static inline bool IS_ERR (const void * ptr)
{ return (unsigned long) ptr >= (unsigned long) -MAX_ERRNO; }
static inline bool IS_ERR_OR_NULL (const void * ptr) { return !ptr || IS_ERR (ptr); }

/* ---- atomics ---- */
#define cmpxchg(ptr, old, new_) ({ \
  typeof (*(ptr)) __o = (old); \
  __atomic_compare_exchange_n ((ptr), &__o, (new_), 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); \
  __o; })

/* ---- module.h ---- */
struct module { int unused; };
#define THIS_MODULE ((struct module *) NULL)
#define MODULE_LICENSE(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_AUTHOR(x)
#define MODULE_DEVICE_TABLE(type, name)
#define module_platform_driver(drv) \
  SIM_UNUSED static void * sim_driver_ref_##drv = &(drv)

/* ---- delays ---- */
static inline void udelay (unsigned long us) { (void) us; }
static inline void ndelay (unsigned long ns) { (void) ns; }
static inline void mdelay (unsigned long ms) { (void) ms; }
static inline void msleep (unsigned int ms) { (void) ms; }
static inline void fsleep (unsigned long us) { (void) us; }
static inline void usleep_range (unsigned long a, unsigned long b) { (void) a; (void) b; }
static inline unsigned long msecs_to_jiffies (unsigned int m) { return m; }

/* ---- spinlocks / mutexes (single thread: a held counter) ---- */
typedef struct { int held; int max_held; } spinlock_t;
#define spin_lock_init(l)      do { (l)->held = 0; (l)->max_held = 0; } while (0)
#define spin_lock_irqsave(l, flags) \
  do { (flags) = 0; if (++(l)->held > (l)->max_held) (l)->max_held = (l)->held; } while (0)
#define spin_unlock_irqrestore(l, flags) do { (void) (flags); (l)->held--; } while (0)
#define spin_lock(l)   do { (l)->held++; } while (0)
#define spin_unlock(l) do { (l)->held--; } while (0)

/* ---- printing ---- */
#define pr_err(...)   ((void) 0)
#define pr_warn(...)  ((void) 0)
#define pr_info(...)  ((void) 0)
#define pr_debug(...) ((void) 0)
/* sizeof: the device expression is "used" but never evaluated (no member
** access through a pointer the driver has not set yet). */
#define dev_err(dev, ...)   ((void) sizeof (dev))
#define dev_warn(dev, ...)  ((void) sizeof (dev))
#define dev_info(dev, ...)  ((void) sizeof (dev))
#define dev_dbg(dev, ...)   ((void) sizeof (dev))
#define dev_vdbg(dev, ...)  ((void) sizeof (dev))
#define dev_err_probe(dev, err, ...) ((void) sizeof (dev), (int) (err))

/* ---- MMIO simulation ---- */
#define SIM_MAX_BREG 4096
#define SIM_MAX_LOG  16384
struct sim_log_entry { u32 off; u32 bank; u32 val; u8 width; u8 is_write; };
struct sim_mmio {
  u8 *    buf;
  size_t  size;
  int     banked;            /* 1: registers keyed by (off, bank of its window) */
  size_t  bank_stride;       /* window size (0x400 for the SERDES) */
  size_t  bank_sel_off;      /* bank-select register offset inside a window */
  u32     bank[16];
  struct { u32 off, bank, val; } breg[SIM_MAX_BREG];
  int     nbreg;
  struct sim_log_entry log[SIM_MAX_LOG];
  int     nlog;
  int     npoll;
  /* poll outcome from the test: 0 or -ETIMEDOUT; NULL = evaluate condition */
  int  (*poll_hook) (u32 off, u32 bank, int n);
};
static struct sim_mmio sim;

static SIM_UNUSED void sim_mmio_setup (size_t size, int banked)
{
  free (sim.buf);
  memset (&sim, 0, sizeof sim);
  sim.buf = calloc (1, size);
  sim.size = size;
  sim.banked = banked;
}

static SIM_UNUSED size_t sim_off (const volatile void * addr, int width)
{
  uintptr_t a = (uintptr_t) addr, b = (uintptr_t) sim.buf;
  if (!sim.buf || a < b || a + (uintptr_t) width > b + sim.size) {
    char m[160];
    snprintf (m, sizeof m, "MMIO access outside the mapped region: offset %ld (size %zu)",
              (long) (a - b), sim.size);
    hegel_fail_with_origin ("kshim: MMIO out of region", m);
  }
  if ((a - b) % (uintptr_t) width)
    hegel_fail_with_origin ("kshim: MMIO misaligned", "misaligned MMIO access");
  return (size_t) (a - b);
}

static SIM_UNUSED u32 sim_cur_bank (size_t off)
{
  if (!sim.banked) return 0;
  return sim.bank[(off / sim.bank_stride) % 16];
}

static SIM_UNUSED int sim_breg_find (u32 off, u32 bank, int create)
{
  for (int i = 0; i < sim.nbreg; i++)
    if (sim.breg[i].off == off && sim.breg[i].bank == bank) return i;
  if (!create || sim.nbreg >= SIM_MAX_BREG) return -1;
  sim.breg[sim.nbreg].off = off;
  sim.breg[sim.nbreg].bank = bank;
  sim.breg[sim.nbreg].val = 0;
  return sim.nbreg++;
}

static SIM_UNUSED void sim_log (u32 off, u32 bank, u32 val, int width, int is_write)
{
  if (sim.nlog < SIM_MAX_LOG) {
    struct sim_log_entry * e = &sim.log[sim.nlog++];
    e->off = off; e->bank = bank; e->val = val; e->width = (u8) width; e->is_write = (u8) is_write;
  }
}

static SIM_UNUSED u32 sim_read (const volatile void * addr, int width)
{
  size_t off = sim_off (addr, width);
  u32 v = 0;
  if (sim.banked && (off % sim.bank_stride) != sim.bank_sel_off) {
    int i = sim_breg_find ((u32) off, sim_cur_bank (off), 0);
    v = i < 0 ? 0 : sim.breg[i].val;
  } else if (width == 4) {
    memcpy (&v, sim.buf + off, 4);
  } else if (width == 2) {
    u16 h; memcpy (&h, sim.buf + off, 2); v = h;
  } else {
    v = sim.buf[off];
  }
  sim_log ((u32) off, sim_cur_bank (off), v, width, 0);
  return v;
}

static SIM_UNUSED void sim_write (u32 v, volatile void * addr, int width)
{
  size_t off = sim_off (addr, width);
  if (sim.banked && (off % sim.bank_stride) == sim.bank_sel_off) {
    sim.bank[(off / sim.bank_stride) % 16] = v;
    memcpy (sim.buf + off, &v, 4);
  } else if (sim.banked) {
    int i = sim_breg_find ((u32) off, sim_cur_bank (off), 1);
    if (i >= 0) sim.breg[i].val = v;
  } else if (width == 4) {
    memcpy (sim.buf + off, &v, 4);
  } else if (width == 2) {
    u16 h = (u16) v; memcpy (sim.buf + off, &h, 2);
  } else {
    sim.buf[off] = (u8) v;
  }
  sim_log ((u32) off, sim_cur_bank (off), v, width, 1);
}

/* Direct access for tests (no log). */
static SIM_UNUSED u32 sim_reg32 (size_t off) { u32 v; memcpy (&v, sim.buf + off, 4); return v; }
static SIM_UNUSED void sim_set32 (size_t off, u32 v) { memcpy (sim.buf + off, &v, 4); }
static SIM_UNUSED u16 sim_reg16 (size_t off) { u16 v; memcpy (&v, sim.buf + off, 2); return v; }
static SIM_UNUSED void sim_set16 (size_t off, u16 v) { memcpy (sim.buf + off, &v, 2); }
static SIM_UNUSED u32 sim_breg (u32 off, u32 bank)
{ int i = sim_breg_find (off, bank, 0); return i < 0 ? 0 : sim.breg[i].val; }
static SIM_UNUSED void sim_set_breg (u32 off, u32 bank, u32 v)
{ int i = sim_breg_find (off, bank, 1); if (i >= 0) sim.breg[i].val = v; }

#define readl(a)        sim_read ((a), 4)
#define readw(a)        ((u16) sim_read ((a), 2))
#define readb(a)        ((u8) sim_read ((a), 1))
#define ioread32(a)     sim_read ((a), 4)
#define writel(v, a)    sim_write ((u32) (v), (a), 4)
#define writew(v, a)    sim_write ((u32) (u16) (v), (a), 2)
#define writeb(v, a)    sim_write ((u32) (u8) (v), (a), 1)
#define iowrite32(v, a) sim_write ((u32) (v), (a), 4)
#define readl_relaxed(a)     readl (a)
#define writel_relaxed(v, a) writel ((v), (a))

static SIM_UNUSED int sim_poll_outcome (const volatile void * addr, int cond_ok)
{
  int n = sim.npoll++;
  if (sim.poll_hook) {
    size_t off = sim_off (addr, 4);
    return sim.poll_hook ((u32) off, sim_cur_bank (off), n);
  }
  return cond_ok ? 0 : -ETIMEDOUT;
}

#define readl_poll_timeout_atomic(addr, val, cond, delay_us, timeout_us) ({ \
  (void) (delay_us); (void) (timeout_us); \
  (val) = readl (addr); \
  sim_poll_outcome ((addr), (cond)); })
#define readl_poll_timeout(addr, val, cond, sleep_us, timeout_us) \
  readl_poll_timeout_atomic (addr, val, cond, sleep_us, timeout_us)

/* ---- of.h ---- */
#define SIM_MAX_PROPS    8
#define SIM_MAX_CHILDREN 8
struct device_node {
  const char * name;
  bool         available;
  struct { const char * name; u32 val; bool has_val; } props[SIM_MAX_PROPS];
  int          nprops;
  struct device_node * children[SIM_MAX_CHILDREN];
  int          nchildren;
  int          dr_mode_by_phy[8];      /* for of_usb_get_dr_mode_by_phy */
  int          refcount;
};

static SIM_UNUSED void sim_of_add_prop (struct device_node * np, const char * name,
                                        bool has_val, u32 val)
{
  if (np->nprops < SIM_MAX_PROPS) {
    np->props[np->nprops].name = name;
    np->props[np->nprops].has_val = has_val;
    np->props[np->nprops].val = val;
    np->nprops++;
  }
}

static SIM_UNUSED int of_property_read_u32 (const struct device_node * np, const char * name,
                                            u32 * out)
{
  if (!np) return -EINVAL;
  for (int i = 0; i < np->nprops; i++)
    if (!strcmp (np->props[i].name, name)) {
      if (!np->props[i].has_val) return -ENODATA;
      *out = np->props[i].val;
      return 0;
    }
  return -EINVAL;
}

static SIM_UNUSED bool of_property_read_bool (const struct device_node * np, const char * name)
{
  if (!np) return false;
  for (int i = 0; i < np->nprops; i++)
    if (!strcmp (np->props[i].name, name)) return true;
  return false;
}

static SIM_UNUSED int of_get_child_count (const struct device_node * np)
{ return np ? np->nchildren : 0; }

#define for_each_child_of_node_scoped(parent, child) \
  for (struct device_node * child, ** sim_pp_##child = (parent)->children; \
       sim_pp_##child < (parent)->children + (parent)->nchildren && \
       ((child = *sim_pp_##child), 1); \
       sim_pp_##child++)

static SIM_UNUSED struct device_node * of_get_available_child_by_name (
    const struct device_node * np, const char * name)
{
  if (!np) return NULL;
  for (int i = 0; i < np->nchildren; i++)
    if (np->children[i]->available && np->children[i]->name &&
        !strcmp (np->children[i]->name, name)) {
      np->children[i]->refcount++;
      return np->children[i];
    }
  return NULL;
}
static SIM_UNUSED void of_node_put (struct device_node * np) { if (np) np->refcount--; }
#define of_match_ptr(x) (x)

struct of_device_id {
  char         name[32];
  char         type[32];
  char         compatible[128];
  const void * data;
};

#define MAX_PHANDLE_ARGS 16
struct of_phandle_args {
  struct device_node * np;
  int                  args_count;
  uint32_t             args[MAX_PHANDLE_ARGS];
};

/* ---- device ---- */
struct device_attribute;
struct clk;
struct regulator;
struct reset_control;
struct phy;

#define SIM_MAX_CLKS    4
#define SIM_MAX_ACTIONS 8
struct device {
  struct device_node * of_node;
  void *               drvdata;
  const void *         match_data;
  /* clocks by name */
  struct { const char * name; struct clk * clk; } clks[SIM_MAX_CLKS];
  int                  nclks;
  /* runtime PM (kernel semantics: disable_depth starts at 1) */
  int                  rpm_disable_depth;
  int                  rpm_usage;
  int                  rpm_usage_underflow;
  int                  rpm_unbalanced_enable;
  int                  rpm_suspended;
  int                  rpm_fail_resume;     /* pm_runtime_resume_and_get fails */
  /* resources the test provides */
  struct regulator *   vbus;                /* NULL: no "vbus" supply */
  struct reset_control * rstc;
  int                  ioremap_fail;
  int                  phy_create_fail_at;  /* -1: never; else the Nth create fails */
  int                  nphy_created;
  int                  provider_fail;
  int                  regulator_register_fail;
  int                  irq;                 /* platform_get_irq_optional result */
  /* what the driver registered */
  struct phy * (*xlate) (struct device *, const struct of_phandle_args *);
  int                  provider_registered;
  int                  (*irq_handler) (int, void *);
  void *               irq_data;
  int                  attr_created;
  struct { void (*fn) (void *); void * data; } actions[SIM_MAX_ACTIONS];
  int                  nactions;
  struct device *      parent;
};

static inline void * dev_get_drvdata (const struct device * dev) { return dev->drvdata; }
static inline void dev_set_drvdata (struct device * dev, void * d) { dev->drvdata = d; }
static inline const char * dev_name (const struct device * dev) { (void) dev; return "sim"; }
static inline const void * of_device_get_match_data (const struct device * dev)
{ return dev->match_data; }

static SIM_UNUSED int devm_add_action_or_reset (struct device * dev, void (*fn) (void *),
                                                void * data)
{
  if (dev->nactions >= SIM_MAX_ACTIONS) { fn (data); return -ENOMEM; }
  dev->actions[dev->nactions].fn = fn;
  dev->actions[dev->nactions].data = data;
  dev->nactions++;
  return 0;
}
/* What the driver core does when probe fails or the device is unbound. */
static SIM_UNUSED void sim_devres_release (struct device * dev)
{
  while (dev->nactions > 0) {
    dev->nactions--;
    dev->actions[dev->nactions].fn (dev->actions[dev->nactions].data);
  }
}

#define devm_kzalloc(dev, size, gfp) ((void) (dev), calloc (1, (size)))
#define devm_kzalloc_obj(dev, P, ...)  ((typeof (P) *) calloc (1, sizeof (P)))
#define devm_kzalloc_objs(dev, P, n, ...) \
  ((typeof (P) *) calloc ((n) ? (size_t) (n) : 1, sizeof (P)))

struct device_attribute {
  const char * name;
  ssize_t (*show)  (struct device *, struct device_attribute *, char *);
  ssize_t (*store) (struct device *, struct device_attribute *, const char *, size_t);
};
/* used as "static DEVICE_ATTR_RW(role);" */
#define DEVICE_ATTR_RW(_name) \
  struct device_attribute dev_attr_##_name = { \
    .name = #_name, .show = _name##_show, .store = _name##_store }
static inline int device_create_file (struct device * dev, const struct device_attribute * a)
{ (void) a; dev->attr_created++; return 0; }
static inline void device_remove_file (struct device * dev, const struct device_attribute * a)
{ (void) a; dev->attr_created--; }

static SIM_UNUSED bool sysfs_streq (const char * a, const char * b)
{
  /* equal, ignoring one trailing newline on either string */
  size_t la = strlen (a), lb = strlen (b);
  if (la && a[la - 1] == '\n') la--;
  if (lb && b[lb - 1] == '\n') lb--;
  return la == lb && !memcmp (a, b, la);
}

/* ---- PM ---- */
struct dev_pm_ops {
  int (*suspend) (struct device *);
  int (*resume) (struct device *);
  int (*suspend_noirq) (struct device *);
  int (*resume_noirq) (struct device *);
};
/* used as "static DEFINE_SIMPLE_DEV_PM_OPS(...);" */
#define DEFINE_SIMPLE_DEV_PM_OPS(name, s, r) \
  const struct dev_pm_ops name = { .suspend = (s), .resume = (r) }
#define NOIRQ_SYSTEM_SLEEP_PM_OPS(s, r) .suspend_noirq = (s), .resume_noirq = (r),
#define pm_ptr(x)       (x)
#define pm_sleep_ptr(x) (x)

static SIM_UNUSED void pm_runtime_enable (struct device * dev)
{
  if (dev->rpm_disable_depth > 0) dev->rpm_disable_depth--;
  else dev->rpm_unbalanced_enable++;
}
static SIM_UNUSED void pm_runtime_disable (struct device * dev) { dev->rpm_disable_depth++; }
static SIM_UNUSED int devm_pm_runtime_enable (struct device * dev)
{ pm_runtime_enable (dev); return 0; }
static SIM_UNUSED void sim_rpm_put (struct device * dev)
{
  if (dev->rpm_usage <= 0) { dev->rpm_usage_underflow++; dev->rpm_usage = 0; }
  else dev->rpm_usage--;
}
static SIM_UNUSED int pm_runtime_get_sync (struct device * dev) { dev->rpm_usage++; return 0; }
static SIM_UNUSED void pm_runtime_get_noresume (struct device * dev) { dev->rpm_usage++; }
static SIM_UNUSED int pm_runtime_put (struct device * dev) { sim_rpm_put (dev); return 0; }
static SIM_UNUSED void pm_runtime_put_noidle (struct device * dev) { sim_rpm_put (dev); }
static SIM_UNUSED int pm_runtime_resume_and_get (struct device * dev)
{
  if (dev->rpm_fail_resume) return -EIO;
  dev->rpm_usage++;
  return 0;
}
static SIM_UNUSED bool pm_runtime_suspended (struct device * dev) { return dev->rpm_suspended; }

/* ---- platform device ---- */
struct platform_device {
  const char *  name;
  struct device dev;
};
struct device_driver {
  const char *                name;
  const struct of_device_id * of_match_table;
  const struct dev_pm_ops *   pm;
};
struct platform_driver {
  int  (*probe) (struct platform_device *);
  void (*remove) (struct platform_device *);
  struct device_driver driver;
};
static inline void platform_set_drvdata (struct platform_device * p, void * d) { p->dev.drvdata = d; }
static inline void * platform_get_drvdata (const struct platform_device * p) { return p->dev.drvdata; }
static SIM_UNUSED void __iomem * devm_platform_ioremap_resource (struct platform_device * p,
                                                                 unsigned int i)
{
  (void) i;
  if (p->dev.ioremap_fail) return ERR_PTR (-ENOMEM);
  return sim.buf;
}
static inline int platform_get_irq_optional (struct platform_device * p, unsigned int n)
{ (void) n; return p->dev.irq; }

/* ---- interrupts ---- */
typedef enum { IRQ_NONE = 0, IRQ_HANDLED = 1, IRQ_WAKE_THREAD = 2 } irqreturn_t;
#define IRQF_SHARED 0x80
typedef irqreturn_t (*irq_handler_t) (int, void *);
static SIM_UNUSED int devm_request_irq (struct device * dev, unsigned int irq,
                                        irq_handler_t h, unsigned long flags,
                                        const char * name, void * data)
{
  (void) irq; (void) flags; (void) name;
  dev->irq_handler = (int (*) (int, void *)) h;
  dev->irq_data = data;
  return 0;
}

/* ---- work / wait ---- */
struct work_struct { void (*func) (struct work_struct *); int pending; int ran; };
#define INIT_WORK(w, f) do { (w)->func = (f); (w)->pending = 0; (w)->ran = 0; } while (0)
/* A work item never INIT_WORK'd has func == NULL: the kernel worker would
** call a NULL function (and DEBUG_OBJECTS_WORK would warn).  A finding. */
static SIM_UNUSED bool schedule_work (struct work_struct * w)
{
  if (!w->func)
    hegel_fail_with_origin ("kshim: schedule_work on uninitialized work",
                            "schedule_work() on a work_struct that was never INIT_WORK'd");
  bool was = w->pending; w->pending = 1; return !was;
}
static SIM_UNUSED void sim_run_work (struct work_struct * w)
{ if (w->pending && w->func) { w->pending = 0; w->func (w); w->ran++; } }

typedef struct { int woken; } wait_queue_head_t;
#define init_waitqueue_head(q) do { (q)->woken = 0; } while (0)
#define wake_up_all(q) do { (q)->woken++; } while (0)
/* single thread: nobody can change the condition while we wait */
#define wait_event_timeout(wq, cond, timeout) ((void) (wq), (void) (timeout), (cond) ? 1L : 0L)

/* ---- clocks ---- */
struct clk { int enabled; unsigned long rate; int fail_prepare; int prepared_total; };
static SIM_UNUSED struct clk * devm_clk_get (struct device * dev, const char * id)
{
  for (int i = 0; i < dev->nclks; i++)
    if (!strcmp (dev->clks[i].name, id)) return dev->clks[i].clk;
  return ERR_PTR (-ENOENT);
}
static SIM_UNUSED int clk_prepare_enable (struct clk * c)
{
  if (!c) return 0;
  if (c->fail_prepare) return -EIO;
  c->enabled++; c->prepared_total++;
  return 0;
}
static SIM_UNUSED void clk_disable_unprepare (struct clk * c)
{
  if (!c) return;
  if (c->enabled <= 0)
    hegel_fail_with_origin ("kshim: clk underflow", "clk_disable_unprepare on a disabled clock");
  c->enabled--;
}
static inline unsigned long clk_get_rate (struct clk * c) { return c ? c->rate : 0; }

/* ---- regulators ---- */
/* enable_count is this consumer's use count, as the regulator core keeps it;
** hw_on_at_boot: the supply was already on (bootloader); an exclusive get
** then takes it over with a use count of 1 (regulator core behaviour). */
struct regulator {
  int enable_count; int hw_enabled; int hw_calls; int fail_enable; int underflow;
  int hw_on_at_boot; int get_err; int exclusive;
};
static SIM_UNUSED int regulator_enable (struct regulator * r)
{
  if (r->fail_enable) return -EIO;
  r->enable_count++;
  return 0;
}
static SIM_UNUSED int regulator_disable (struct regulator * r)
{
  if (r->enable_count <= 0) { r->underflow++; return -EIO; }
  if (--r->enable_count == 0) r->hw_on_at_boot = 0;
  return 0;
}
static SIM_UNUSED int regulator_is_enabled (struct regulator * r)
{ return r->enable_count > 0 || r->hw_on_at_boot; }
static SIM_UNUSED int regulator_hardware_enable (struct regulator * r, bool enable)
{ r->hw_enabled = enable; r->hw_calls++; return 0; }
static SIM_UNUSED struct regulator * devm_regulator_get_exclusive (struct device * d, const char * id)
{
  (void) id;
  if (!d->vbus) return ERR_PTR (-ENODEV);
  if (d->vbus->get_err) return ERR_PTR (d->vbus->get_err);
  d->vbus->exclusive = 1;
  if (d->vbus->hw_on_at_boot && d->vbus->enable_count == 0) d->vbus->enable_count = 1;
  return d->vbus;
}
static SIM_UNUSED struct regulator * devm_regulator_get_optional (struct device * d, const char * id)
{
  (void) id;
  if (!d->vbus) return ERR_PTR (-ENODEV);
  if (d->vbus->get_err) return ERR_PTR (d->vbus->get_err);
  return d->vbus;
}

struct regulator_dev { void * driver_data; };
struct regulator_ops {
  int (*enable) (struct regulator_dev *);
  int (*disable) (struct regulator_dev *);
  int (*is_enabled) (struct regulator_dev *);
};
enum regulator_type { REGULATOR_VOLTAGE, REGULATOR_CURRENT };
struct regulator_desc {
  const char * name;
  const char * of_match;
  const struct regulator_ops * ops;
  enum regulator_type type;
  struct module * owner;
  int fixed_uV;
  unsigned n_voltages;
};
struct regulator_config {
  struct device *      dev;
  struct device_node * of_node;
  void *               driver_data;
};
static SIM_UNUSED struct regulator_dev sim_rdev;
static SIM_UNUSED const struct regulator_desc * sim_rdesc;
static SIM_UNUSED struct regulator_dev * devm_regulator_register (struct device * dev,
    const struct regulator_desc * desc, const struct regulator_config * cfg)
{
  if (dev->regulator_register_fail) return ERR_PTR (-EINVAL);
  sim_rdev.driver_data = cfg->driver_data;
  sim_rdesc = desc;
  return &sim_rdev;
}
static inline void * rdev_get_drvdata (struct regulator_dev * r) { return r->driver_data; }

/* ---- resets ---- */
struct reset_control {
  int deasserted;          /* current level (shared: count) */
  int deassert_calls, assert_calls, reset_calls;
  int fail_deassert;
  int underflow;
};
static SIM_UNUSED int reset_control_deassert (struct reset_control * r)
{
  if (!r) return 0;
  if (r->fail_deassert) return -EIO;
  r->deassert_calls++; r->deasserted++;
  return 0;
}
static SIM_UNUSED int reset_control_assert (struct reset_control * r)
{
  if (!r) return 0;
  r->assert_calls++;
  /* shared reset: an assert without a matching deassert is a kernel WARN */
  if (r->deasserted <= 0) r->underflow++;
  else r->deasserted--;
  return 0;
}
static SIM_UNUSED int reset_control_reset (struct reset_control * r)
{ if (r) r->reset_calls++; return 0; }
static SIM_UNUSED struct reset_control * devm_reset_control_get (struct device * d, const char * id)
{ (void) id; return d->rstc ? d->rstc : ERR_PTR (-ENOENT); }
static SIM_UNUSED struct reset_control * devm_reset_control_array_get_optional_shared (struct device * d)
{ return d->rstc; }
static SIM_UNUSED struct reset_control * devm_reset_control_get_shared_deasserted (
    struct device * d, const char * id)
{
  (void) id;
  if (!d->rstc) return ERR_PTR (-ENOENT);
  int r = reset_control_deassert (d->rstc);
  if (r) return ERR_PTR (r);
  return d->rstc;
}

/* ---- mux ---- */
struct mux_state { int unused; };
static inline struct mux_state * devm_mux_state_get_optional_selected (struct device * d,
                                                                      const char * n)
{ (void) d; (void) n; return NULL; }

/* ---- extcon ---- */
#define EXTCON_NONE     0
#define EXTCON_USB      1
#define EXTCON_USB_HOST 2
struct extcon_dev { int state[8]; int set_calls; };
static SIM_UNUSED struct extcon_dev * devm_extcon_dev_allocate (struct device * d,
                                                               const unsigned int * cable)
{ (void) d; (void) cable; return calloc (1, sizeof (struct extcon_dev)); }
static inline int devm_extcon_dev_register (struct device * d, struct extcon_dev * e)
{ (void) d; (void) e; return 0; }
static SIM_UNUSED int extcon_set_state_sync (struct extcon_dev * e, unsigned int id, bool st)
{ if (e && id < 8) { e->state[id] = st; e->set_calls++; } return 0; }

/* ---- usb/of.h ---- */
enum usb_dr_mode {
  USB_DR_MODE_UNKNOWN,
  USB_DR_MODE_HOST,
  USB_DR_MODE_PERIPHERAL,
  USB_DR_MODE_OTG,
};
static SIM_UNUSED enum usb_dr_mode of_usb_get_dr_mode_by_phy (struct device_node * np, int idx)
{
  if (!np || idx < 0 || idx >= 8) return USB_DR_MODE_UNKNOWN;
  return (enum usb_dr_mode) np->dr_mode_by_phy[idx];
}

/* ---- linux/phy.h (net) ---- */
typedef enum {
  PHY_INTERFACE_MODE_NA,
  PHY_INTERFACE_MODE_INTERNAL,
  PHY_INTERFACE_MODE_MII,
  PHY_INTERFACE_MODE_GMII,
  PHY_INTERFACE_MODE_SGMII,
  PHY_INTERFACE_MODE_TBI,
  PHY_INTERFACE_MODE_RGMII,
  PHY_INTERFACE_MODE_1000BASEX,
  PHY_INTERFACE_MODE_2500BASEX,
  PHY_INTERFACE_MODE_USXGMII,
  PHY_INTERFACE_MODE_10GBASER,
  PHY_INTERFACE_MODE_MAX,
} phy_interface_t;

/* ---- linux/phy/phy.h (generic PHY framework) ---- */
enum phy_mode {
  PHY_MODE_INVALID,
  PHY_MODE_USB_HOST,
  PHY_MODE_USB_HOST_LS,
  PHY_MODE_USB_HOST_FS,
  PHY_MODE_USB_HOST_HS,
  PHY_MODE_USB_HOST_SS,
  PHY_MODE_USB_DEVICE,
  PHY_MODE_USB_DEVICE_LS,
  PHY_MODE_USB_DEVICE_FS,
  PHY_MODE_USB_DEVICE_HS,
  PHY_MODE_USB_DEVICE_SS,
  PHY_MODE_USB_OTG,
  PHY_MODE_UFS_HS_A,
  PHY_MODE_UFS_HS_B,
  PHY_MODE_PCIE,
  PHY_MODE_ETHERNET,
  PHY_MODE_MIPI_DPHY,
  PHY_MODE_SATA,
  PHY_MODE_LVDS,
  PHY_MODE_DP,
  PHY_MODE_MAX_SIM,
};

struct phy_ops {
  int (*init) (struct phy *);
  int (*exit) (struct phy *);
  int (*power_on) (struct phy *);
  int (*power_off) (struct phy *);
  int (*set_mode) (struct phy *, enum phy_mode, int);
  int (*set_speed) (struct phy *, int);
  struct module * owner;
};
struct phy {
  struct device          dev;
  const struct phy_ops * ops;
  void *                 drvdata;
  int                    id;
};
struct phy_provider { int unused; };

static inline void * phy_get_drvdata (struct phy * p) { return p->drvdata; }
static inline void phy_set_drvdata (struct phy * p, void * d) { p->drvdata = d; }

static struct phy * sim_last_phy;
static SIM_UNUSED struct phy * devm_phy_create (struct device * dev, struct device_node * np,
                                                const struct phy_ops * ops)
{
  (void) np;
  int n = dev->nphy_created++;
  if (dev->phy_create_fail_at >= 0 && n == dev->phy_create_fail_at) return ERR_PTR (-ENOMEM);
  struct phy * p = calloc (1, sizeof *p);
  p->ops = ops;
  p->id = n;
  p->dev.parent = dev;
  sim_last_phy = p;
  return p;
}
static SIM_UNUSED struct phy * of_phy_simple_xlate (struct device * dev,
                                                    const struct of_phandle_args * args)
{ (void) dev; (void) args; return ERR_PTR (-ENODEV); }

static SIM_UNUSED struct phy_provider sim_provider;
#define devm_of_phy_provider_register(dev, xl) sim_provider_register ((dev), (xl))
static SIM_UNUSED struct phy_provider * sim_provider_register (struct device * dev,
    struct phy * (*xl) (struct device *, const struct of_phandle_args *))
{
  if (dev->provider_fail) return ERR_PTR (-ENOMEM);
  dev->xlate = xl;
  dev->provider_registered = 1;
  return &sim_provider;
}

/* A fresh platform device for a test: runtime PM disabled (depth 1), no
** phy-create failure, no irq. */
static SIM_UNUSED void sim_pdev_init (struct platform_device * pdev, struct device_node * np)
{
  memset (pdev, 0, sizeof *pdev);
  pdev->name = "sim";
  pdev->dev.of_node = np;
  pdev->dev.rpm_disable_depth = 1;
  pdev->dev.phy_create_fail_at = -1;
  pdev->dev.irq = -ENXIO;
}

#endif /* KSHIM_H */
