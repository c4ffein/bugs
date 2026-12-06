/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stubs for what arch/mips/txx9/rbtx4927/setup.c calls outside itself
** (CONFIG_PCI off).  Include AFTER the kernel setup.c.  Every call is
** counted; platform devices and gpio lookups are recorded; gpiod_get,
** platform_device_alloc and platform_device_add fail when the test says so. */
#ifndef RBTX_SETUP_STUBS_H
#define RBTX_SETUP_STUBS_H

#include <string.h>

struct resource txx9_ce_res[8] = {
  [2] = { .start = 0x14000000UL, .end = 0x140fffffUL },
};
unsigned int txx9_cpu_clock;
void (*_machine_restart) (char * command);
void (*_machine_halt) (void);

/* call counters */
static int st_tx4927_setup, st_tx4938_setup, st_tx4927_time_init, st_tx4927_wdt_init;
static int st_mtd_mask, st_mtd_calls, st_tx4927_dmac, st_tx4927_aclc, st_tx4938_dmac;
static int st_tx4938_aclc, st_iocled, st_sio_init, st_gpio_init, st_halt;
static unsigned long st_halt_seq;            /* fake_mmio_seq when halt ran */
static unsigned long st_gpio_init_base;
static unsigned int st_gpio_init_num;
static unsigned long st_iocled_base;
static unsigned int st_iocled_num;
static int st_dmac_arg[2], st_aclc_arg[2];

/* gpiod */
static int st_gpiod_get_fail, st_gpiod_get, st_gpiod_put, st_gpiod_get_ok;
static struct gpio_desc * st_gpiod_handle = (struct gpio_desc *) 0x1000;
#define ST_MAX_TABLES 8
static struct gpiod_lookup_table * st_tables[ST_MAX_TABLES];
static int st_ntables;

/* platform devices */
#define ST_MAX_PDEV 16
#define ST_MAX_RES  4
struct st_pdev_rec {
  const char * name;
  int id;
  unsigned int nres;
  struct resource res[ST_MAX_RES];
};
static struct st_pdev_rec st_pdev[ST_MAX_PDEV];
static int st_npdev, st_pdev_overflow;
static int st_alloc_fail, st_add_fail, st_alloc_calls, st_add_calls, st_put_calls;
static struct platform_device st_alloc_dev;
static int st_put_of_alloc;   /* put called on the device alloc returned */

static void st_reset (void)
{
  st_tx4927_setup = st_tx4938_setup = st_tx4927_time_init = st_tx4927_wdt_init = 0;
  st_mtd_mask = st_mtd_calls = st_tx4927_dmac = st_tx4927_aclc = st_tx4938_dmac = 0;
  st_tx4938_aclc = st_iocled = st_sio_init = st_gpio_init = st_halt = 0;
  st_halt_seq = 0;
  st_gpio_init_base = 0; st_gpio_init_num = 0;
  st_iocled_base = 0; st_iocled_num = 0;
  memset (st_dmac_arg, 0, sizeof st_dmac_arg);
  memset (st_aclc_arg, 0, sizeof st_aclc_arg);
  st_gpiod_get_fail = st_gpiod_get = st_gpiod_put = st_gpiod_get_ok = 0;
  memset (st_tables, 0, sizeof st_tables);
  st_ntables = 0;
  memset (st_pdev, 0, sizeof st_pdev);
  st_npdev = st_pdev_overflow = 0;
  st_alloc_fail = st_add_fail = st_alloc_calls = st_add_calls = st_put_calls = 0;
  memset (&st_alloc_dev, 0, sizeof st_alloc_dev);
  st_put_of_alloc = 0;
  txx9_cpu_clock = 0;
  _machine_restart = NULL;
}

static void st_halt_fn (void) { st_halt++; st_halt_seq = fake_mmio_seq; }

/* the board vector's other members (irq.c / prom.c are not in this TU) */
void rbtx4927_prom_init (void) { }
void rbtx4927_irq_setup (void) { }

void tx4927_setup (void) { st_tx4927_setup++; }
void tx4938_setup (void) { st_tx4938_setup++; }
void tx4927_time_init (unsigned int tmrnr) { (void) tmrnr; st_tx4927_time_init++; }
void tx4927_wdt_init (void) { st_tx4927_wdt_init++; }
void tx4927_mtd_init (int ch) { st_mtd_calls++; if (ch >= 0 && ch < 31) st_mtd_mask |= 1 << ch; }
void tx4927_dmac_init (int memcpy_chan) { st_tx4927_dmac++; st_dmac_arg[0] = memcpy_chan; }
void tx4927_aclc_init (unsigned int out, unsigned int in)
{
  st_tx4927_aclc++; st_aclc_arg[0] = (int) out; st_aclc_arg[1] = (int) in;
}
void tx4938_dmac_init (int c0, int c1) { st_tx4938_dmac++; st_dmac_arg[0] = c0; st_dmac_arg[1] = c1; }
void tx4938_aclc_init (void) { st_tx4938_aclc++; }
void tx4927_sio_init (unsigned int sclk, unsigned int cts_mask)
{
  (void) sclk; (void) cts_mask; st_sio_init++;
}
int txx9_gpio_init (unsigned long baseaddr, unsigned int num)
{
  st_gpio_init++; st_gpio_init_base = baseaddr; st_gpio_init_num = num;
  return 0;
}
void txx9_iocled_init (unsigned long baseaddr, unsigned int num, const char * color,
                       char ** deftriggers)
{
  (void) color; (void) deftriggers;
  st_iocled++; st_iocled_base = baseaddr; st_iocled_num = num;
}

struct gpio_desc * gpiod_get (struct device * dev, const char * con_id, enum gpiod_flags flags)
{
  (void) dev; (void) con_id; (void) flags;
  st_gpiod_get++;
  if (st_gpiod_get_fail)
    return ERR_PTR (-2);
  st_gpiod_get_ok++;
  return st_gpiod_handle;
}
void gpiod_put (struct gpio_desc * desc) { (void) desc; st_gpiod_put++; }

void gpiod_add_lookup_table (struct gpiod_lookup_table * table)
{
  if (st_ntables < ST_MAX_TABLES)
    st_tables[st_ntables] = table;
  st_ntables++;
}

struct platform_device * platform_device_register_simple (const char * name, int id,
                                                          const struct resource * res,
                                                          unsigned int num)
{
  if (st_npdev >= ST_MAX_PDEV || num > ST_MAX_RES) { st_pdev_overflow++; return NULL; }
  struct st_pdev_rec * r = &st_pdev[st_npdev++];
  r->name = name;
  r->id = id;
  r->nres = num;
  if (num)
    memcpy (r->res, res, num * sizeof *res);
  return NULL;
}

struct platform_device * platform_device_alloc (const char * name, int id)
{
  st_alloc_calls++;
  if (st_alloc_fail)
    return NULL;
  st_alloc_dev.name = name;
  st_alloc_dev.id = id;
  st_alloc_dev.dev.init_name = "leds-gpio.0";
  return &st_alloc_dev;
}
int platform_device_add (struct platform_device * pdev)
{
  (void) pdev;
  st_add_calls++;
  return st_add_fail ? -12 : 0;
}
void platform_device_put (struct platform_device * pdev)
{
  st_put_calls++;
  if (pdev == &st_alloc_dev)
    st_put_of_alloc++;
}

static const struct st_pdev_rec * st_find_pdev (const char * name)
{
  int i;
  for (i = 0; i < st_npdev && i < ST_MAX_PDEV; i++)
    if (st_pdev[i].name && strcmp (st_pdev[i].name, name) == 0)
      return &st_pdev[i];
  return NULL;
}

/* Draw a value for the CCFG/CRIR registers.  pcode: 0x4927 / 0x4937 / 0x4938
** most of the time, any 16-bit value sometimes. */
static unsigned st_draw_pcode (hegel_testcase * tc)
{
  int k = hegel_draw_int (tc, 0, 3);
  if (k == 0) return 0x4927;
  if (k == 1) return 0x4937;
  if (k == 2) return 0x4938;
  return (unsigned) hegel_draw_int (tc, 0, 0xffff);
}

static void st_set_ccfg (hegel_testcase * tc, unsigned pcode)
{
  uint64_t ccfg = hegel_draw_u64 (tc, 0, UINT64_MAX);
  uint64_t crir_hi = hegel_draw_u64 (tc, 0, 0xffffffffULL);
  uint64_t crir_lo = (uint64_t) hegel_draw_int (tc, 0, 0xffff);
  fake_mmio_set ((uintptr_t) &tx4927_ccfgptr->ccfg, ccfg);
  fake_mmio_set ((uintptr_t) &tx4927_ccfgptr->crir,
                 (crir_hi << 32) | ((uint64_t) pcode << 16) | crir_lo);
}

#endif
