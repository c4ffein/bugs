/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for what drivers/perf/amlogic/*.c use (H24), written
** from the APIs' documented behaviour, no kernel code copied.  MMIO goes to
** h_readl / h_writel, defined by the test harness (a register-file model).
** The platform / perf / cpuhp calls record what the driver asked for and
** can be made to fail. */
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

#include "hegel_c.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t s64;
typedef unsigned short umode_t;
typedef unsigned int gfp_t;

#define __iomem
#define __init
#define __exit
#define __user
#define __stringify_1(x...) #x
#define __stringify(x...) __stringify_1 (x)
#define BIT(n) (1UL << (n))
#define BITS_PER_LONG 64
#define BITS_PER_TYPE(t) (sizeof (t) * 8)
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) ((type *) ((char *) (ptr) - offsetof (type, member)))
#define GFP_KERNEL 0u
#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#endif

#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *) e; }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline bool IS_ERR (const void *p) { return (unsigned long) p >= (unsigned long) -MAX_ERRNO; }

#define WARN_ON(c) ({ int _hw = !!(c); if (_hw) hegel_fail ("WARN_ON hit: " #c); _hw; })
#define BUILD_BUG_ON(c) ((void) sizeof (char[1 - 2 * !!(c)]))
#define dev_dbg(dev, ...) do { (void) (dev); } while (0)
#define pr_notice(...) do { } while (0)

static inline int hweight64 (u64 x) { return __builtin_popcountll (x); }

static inline unsigned long find_next_bit (const unsigned long *addr, unsigned long size,
                                           unsigned long off)
{
  for (; off < size; off++)
    if (addr[off / BITS_PER_LONG] & (1UL << (off % BITS_PER_LONG)))
      return off;
  return size;
}
#define for_each_set_bit(bit, addr, size) \
  for ((bit) = 0; (bit) = find_next_bit ((addr), (size), (bit)), (bit) < (size); (bit)++)

/* ---- MMIO, routed to the harness's register model ---- */
static u32 h_readl (const volatile void *addr);
static void h_writel (u32 v, volatile void *addr);
#define readl(a) h_readl (a)
#define writel(v, a) h_writel ((u32) (v), (a))

/* ---- sysfs ---- */
struct kobject { int unused; };
struct attribute { const char *name; umode_t mode; };
struct device;
struct device_attribute {
  struct attribute attr;
  ssize_t (*show) (struct device *dev, struct device_attribute *attr, char *buf);
  ssize_t (*store) (struct device *dev, struct device_attribute *attr, const char *buf, size_t n);
};
#define __ATTR(_name, _mode, _show, _store) \
  { .attr = { .name = __stringify (_name), .mode = (_mode) }, .show = (_show), .store = (_store) }
struct attribute_group {
  const char *name;
  umode_t (*is_visible) (struct kobject *kobj, struct attribute *attr, int n);
  struct attribute **attrs;
};
static inline int sysfs_emit (char *buf, const char *fmt, ...)
{
  va_list ap;
  int n;
  va_start (ap, fmt);
  n = vsnprintf (buf, PAGE_SIZE, fmt, ap);
  va_end (ap);
  return n;
}

/* ---- devices ---- */
struct device {
  struct kobject kobj;
  void *drvdata;
  const char *name;
};
struct platform_device { struct device dev; };
static inline void *dev_get_drvdata (const struct device *d) { return d->drvdata; }
static inline void dev_set_drvdata (struct device *d, void *p) { d->drvdata = p; }
#define kobj_to_dev(k) container_of (k, struct device, kobj)
static inline void platform_set_drvdata (struct platform_device *p, void *d) { p->dev.drvdata = d; }
static inline void *platform_get_drvdata (const struct platform_device *p) { return p->dev.drvdata; }
static inline const char *dev_name (const struct device *d) { return d->name ? d->name : "pdev"; }

/* Test-controlled platform resources and failures. */
static const void *h_match_data;
static void *h_resources[8];
static int h_nresources;
static int h_fail_ioremap_at = -1, h_irq_ret = 42, h_request_irq_ret, h_cpuhp_setup_ret = 100,
           h_cpuhp_add_ret, h_pmu_register_ret;
static int h_cpuhp_states, h_cpuhp_instances, h_pmus_registered;
typedef int irqreturn_t;
#define IRQ_HANDLED 1
#define IRQ_NONE 0
#define IRQF_NOBALANCING 0x800
typedef irqreturn_t (*irq_handler_t) (int, void *);
static irq_handler_t h_irq_handler;
static void *h_irq_dev_id;
static int h_irq_num;

static inline const void *of_device_get_match_data (const struct device *d)
{
  (void) d;
  return h_match_data;
}
static inline void __iomem *devm_platform_ioremap_resource (struct platform_device *p,
                                                            unsigned int i)
{
  (void) p;
  if ((int) i == h_fail_ioremap_at || (int) i >= h_nresources)
    return ERR_PTR (-ENOMEM);
  return h_resources[i];
}
static inline int platform_get_irq (struct platform_device *p, unsigned int n)
{
  (void) p; (void) n;
  return h_irq_ret;
}
static inline int devm_request_irq (struct device *d, unsigned int irq, irq_handler_t h,
                                    unsigned long flags, const char *name, void *dev_id)
{
  (void) d; (void) flags; (void) name;
  if (h_request_irq_ret)
    return h_request_irq_ret;
  h_irq_handler = h;
  h_irq_dev_id = dev_id;
  h_irq_num = (int) irq;
  return 0;
}
#define devm_kzalloc_obj(dev, T, ...) ((typeof (T) *) calloc (1, sizeof (T)))
static inline char *devm_kasprintf (struct device *d, gfp_t g, const char *fmt, ...)
{
  va_list ap;
  char *s = NULL;
  (void) d; (void) g;
  va_start (ap, fmt);
  if (vasprintf (&s, fmt, ap) < 0)
    s = NULL;
  va_end (ap);
  return s;
}

/* ---- cpus / cpuhp ---- */
struct hlist_node { struct hlist_node *next, **pprev; };
#define hlist_entry_safe(ptr, type, member) \
  ({ __auto_type _hp = (ptr); _hp ? container_of (_hp, type, member) : NULL; })
enum cpuhp_state { CPUHP_INVALID = -1, CPUHP_AP_ONLINE_DYN = 100, CPUHP_AP_ONLINE_DYN_END = 130 };
struct cpumask { unsigned long bits[1]; };
static struct cpumask h_online = { { 0xf } }; /* cpus 0-3 */
#define cpu_online_mask (&h_online)
static unsigned int nr_cpu_ids = 4;
static struct cpumask h_cpumask_of[64];
static inline const struct cpumask *cpumask_of (int cpu)
{
  h_cpumask_of[cpu].bits[0] = 1UL << cpu;
  return &h_cpumask_of[cpu];
}
#define cpumask_pr_args(m) (int) nr_cpu_ids, (m)->bits
static inline unsigned int cpumask_any_but (const struct cpumask *m, unsigned int cpu)
{
  for (unsigned int i = 0; i < nr_cpu_ids; i++)
    if (i != cpu && (m->bits[0] & (1UL << i)))
      return i;
  return nr_cpu_ids;
}
static int h_cur_cpu;
#define raw_smp_processor_id() h_cur_cpu
static int (*h_cpuhp_teardown) (unsigned int cpu, struct hlist_node *node);
static struct hlist_node *h_cpuhp_node;
static inline int cpuhp_setup_state_multi (enum cpuhp_state s, const char *name,
                                           int (*startup) (unsigned int, struct hlist_node *),
                                           int (*teardown) (unsigned int, struct hlist_node *))
{
  (void) s; (void) name; (void) startup;
  if (h_cpuhp_setup_ret < 0)
    return h_cpuhp_setup_ret;
  h_cpuhp_states++;
  h_cpuhp_teardown = teardown;
  return h_cpuhp_setup_ret;
}
static inline int cpuhp_state_add_instance_nocalls (enum cpuhp_state s, struct hlist_node *n)
{
  (void) s;
  if (h_cpuhp_add_ret)
    return h_cpuhp_add_ret;
  h_cpuhp_instances++;
  h_cpuhp_node = n;
  return 0;
}
static inline int cpuhp_state_remove_instance_nocalls (enum cpuhp_state s, struct hlist_node *n)
{
  (void) s; (void) n;
  h_cpuhp_instances--;
  return 0;
}
static inline void cpuhp_remove_state (enum cpuhp_state s) { (void) s; h_cpuhp_states--; }
static int h_affinity_ret, h_migrations;
static inline int irq_set_affinity (unsigned int irq, const struct cpumask *m)
{
  (void) irq; (void) m;
  return h_affinity_ret;
}

/* ---- perf ---- */
typedef struct { long long counter; } local64_t;
static inline void local64_set (local64_t *l, long long v) { l->counter = v; }
static inline long long local64_read (const local64_t *l) { return l->counter; }
#define PERF_EF_START 0x01
#define PERF_EF_RELOAD 0x02
#define PERF_EF_UPDATE 0x04
#define PERF_ATTACH_TASK 0x04
#define PERF_PMU_CAP_NO_EXCLUDE 0x0040
#define perf_invalid_context (-1)
struct module;
#define THIS_MODULE ((struct module *) 0)
struct perf_event;
struct pmu {
  struct module *module;
  struct device *parent;
  int capabilities;
  int task_ctx_nr;
  const struct attribute_group **attr_groups;
  int type;
  int (*event_init) (struct perf_event *event);
  int (*add) (struct perf_event *event, int flags);
  void (*del) (struct perf_event *event, int flags);
  void (*start) (struct perf_event *event, int flags);
  void (*stop) (struct perf_event *event, int flags);
  void (*read) (struct perf_event *event);
};
struct perf_event_attr {
  u32 type;
  u64 config, config1, config2;
  u64 sample_period;
};
struct perf_event {
  struct pmu *pmu;
  struct perf_event_attr attr;
  int cpu;
  unsigned int attach_state;
  local64_t count;
};
static inline bool is_sampling_event (struct perf_event *e) { return e->attr.sample_period != 0; }
struct perf_pmu_events_attr {
  struct device_attribute attr;
  u64 id;
  const char *event_str;
};
static inline int perf_pmu_register (struct pmu *p, const char *name, int type)
{
  (void) name; (void) type;
  if (h_pmu_register_ret)
    return h_pmu_register_ret;
  p->type = 12;
  h_pmus_registered++;
  return 0;
}
static inline void perf_pmu_unregister (struct pmu *p) { (void) p; h_pmus_registered--; }
static inline void perf_pmu_migrate_context (struct pmu *p, int from, int to)
{
  (void) p; (void) from; (void) to;
  h_migrations++;
}
/* include/linux/perf_event.h's PMU_FORMAT_ATTR: a show() printing the
** format string plus a device_attribute named format_attr_<name>. */
#define PMU_FORMAT_ATTR(_name, _format) \
  static ssize_t h_fmt_##_name##_show (struct device *dev, struct device_attribute *attr, \
                                        char *page) \
  { (void) dev; (void) attr; return sprintf (page, _format "\n"); } \
  static struct device_attribute format_attr_##_name = \
    { .attr = { .name = #_name, .mode = 0444 }, .show = h_fmt_##_name##_show }

/* ---- module / platform driver glue ---- */
struct of_device_id { const char *compatible; const void *data; };
struct platform_driver {
  int (*probe) (struct platform_device *);
  void (*remove) (struct platform_device *);
  struct { const char *name; const struct of_device_id *of_match_table; } driver;
};
#define MODULE_DEVICE_TABLE(type, name)
#define module_platform_driver(drv) \
  static struct platform_driver *h_keep_##drv __attribute__((unused)) = &drv
#define MODULE_AUTHOR(s)
#define MODULE_LICENSE(s)
#define MODULE_DESCRIPTION(s)

#endif /* H24_KSHIM_H */
