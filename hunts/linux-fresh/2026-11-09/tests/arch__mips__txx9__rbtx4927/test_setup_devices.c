/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rbtx4927_device_init + rbtx4927_arch_init / rbtx4937_arch_init
** (arch/mips/txx9/rbtx4927/setup.c), CONFIG_PCI off, after mem_setup.
** gpiod_get, platform_device_alloc and platform_device_add fail on drawn
** cases, so the error paths run too.
**
** Properties:
**  - (resources) rtc-ds1742: one MEM resource, 0x800 bytes, at the board's
**    BRAMRTC offset in CE2; ne: an IO resource of 0x20 ports that starts at
**    the ethernet address relative to the io port base (no wraparound:
**    start <= end) and an IRQ resource on the RTL8019 irq; every resource
**    has end >= start;
**  - (SoC branch) dmac / aclc for the TX4927 when the product code is
**    0x4927, the TX4938 ones otherwise, once each; wdt once, mtd for
**    channels 0 and 1, the IOC LEDs at CE2 + 0x1000 (3 of them);
**  - (error paths, no leak) the leds-gpio device: alloc failing -> no add,
**    no lookup table; add failing -> the device is put exactly once and no
**    table is added; success -> no put, the table is added once with
**    dev_id = the device's name, and the platform data says 2 LEDs;
**  - (gpio balance) arch_init: every successful gpiod_get is put, a failed
**    one is not; sio init and the PIO controller init run once with the
**    SoC's PIO base and pin count. */
#include "hegel_c.h"
#include <stdlib.h>
#include <string.h>
#include "arch/mips/txx9/rbtx4927/setup.c"
#include "rbtx_setup_stubs.h"

static void test_setup_devices (hegel_testcase * tc)
{
  char buf[160];
  int i;
  fake_mmio_reset ();
  st_reset ();
  mips_io_port_base = 0;

  unsigned pcode = st_draw_pcode (tc);
  st_set_ccfg (tc, pcode);
  int is4937_arch = hegel_draw_int (tc, 0, 1);
  st_gpiod_get_fail = hegel_draw_int (tc, 0, 1);
  st_alloc_fail = hegel_draw_int (tc, 0, 1);
  st_add_fail = hegel_draw_int (tc, 0, 1);
  snprintf (buf, sizeof buf, "pcode 0x%04x arch %s gpiod_fail %d alloc_fail %d add_fail %d",
            pcode, is4937_arch ? "4937" : "4927", st_gpiod_get_fail, st_alloc_fail,
            st_add_fail);
  hegel_note (tc, buf);

  rbtx4927_mem_setup ();
  if (is4937_arch)
    rbtx4937_vec.arch_init ();
  else
    rbtx4927_vec.arch_init ();
  rbtx4927_vec.device_init ();

  HEGEL_ASSERT (st_pdev_overflow == 0, "too many platform devices / resources");
  for (i = 0; i < st_npdev; i++) {
    unsigned j;
    for (j = 0; j < st_pdev[i].nres; j++)
      if (!(st_pdev[i].res[j].flags & IORESOURCE_IRQ))
        HEGEL_ASSERT (st_pdev[i].res[j].end >= st_pdev[i].res[j].start,
                      "%s resource %u: end 0x%lx < start 0x%lx", st_pdev[i].name, j,
                      st_pdev[i].res[j].end, st_pdev[i].res[j].start);
  }

  const struct st_pdev_rec * rtc = st_find_pdev ("rtc-ds1742");
  HEGEL_ASSERT (rtc && rtc->nres == 1, "rtc-ds1742 not registered with one resource");
  HEGEL_ASSERT (rtc->res[0].flags == IORESOURCE_MEM, "rtc resource flags 0x%lx", rtc->res[0].flags);
  HEGEL_ASSERT (rtc->res[0].end - rtc->res[0].start + 1 == 0x800, "rtc window 0x%lx bytes",
                rtc->res[0].end - rtc->res[0].start + 1);
  HEGEL_ASSERT (rtc->res[0].start == TXX9_CE (2) + 0x00010000, "rtc at 0x%lx, CE2 = 0x%lx",
                rtc->res[0].start, TXX9_CE (2));

  const struct st_pdev_rec * ne = st_find_pdev ("ne");
  HEGEL_ASSERT (ne && ne->nres == 2, "ne not registered with two resources");
  HEGEL_ASSERT (ne->res[0].flags == IORESOURCE_IO, "ne resource 0 flags 0x%lx", ne->res[0].flags);
  HEGEL_ASSERT (ne->res[0].end - ne->res[0].start + 1 == 0x20, "ne io window %lu ports",
                ne->res[0].end - ne->res[0].start + 1);
  HEGEL_ASSERT (ne->res[0].start == TXX9_CE (2) + 0x00020000 + 0x280,
                "ne io port 0x%lx, expected CE2 + 0x20280 = 0x%lx", ne->res[0].start,
                TXX9_CE (2) + 0x00020280UL);
  HEGEL_ASSERT (ne->res[1].flags == IORESOURCE_IRQ
                && ne->res[1].start == (unsigned long) RBTX4927_RTL_8019_IRQ,
                "ne irq resource %lu flags 0x%lx", ne->res[1].start, ne->res[1].flags);
  HEGEL_ASSERT (st_find_pdev ("txx9aclc-generic") != NULL, "txx9aclc-generic not registered");

  int is4927 = pcode == 0x4927;
  HEGEL_ASSERT (st_tx4927_dmac == is4927 && st_tx4927_aclc == is4927
                && st_tx4938_dmac == !is4927 && st_tx4938_aclc == !is4927,
                "pcode 0x%04x: dmac 4927 x%d 4938 x%d, aclc 4927 x%d 4938 x%d", pcode,
                st_tx4927_dmac, st_tx4938_dmac, st_tx4927_aclc, st_tx4938_aclc);
  HEGEL_ASSERT (st_tx4927_wdt_init == 1, "wdt init x%d", st_tx4927_wdt_init);
  HEGEL_ASSERT (st_mtd_calls == 2 && st_mtd_mask == 3, "mtd init x%d mask 0x%x", st_mtd_calls,
                st_mtd_mask);
  HEGEL_ASSERT (st_iocled == 1 && st_iocled_base == TXX9_CE (2) + 0x1000 && st_iocled_num == 3,
                "iocled x%d at 0x%lx num %u", st_iocled, st_iocled_base, st_iocled_num);

  /* leds-gpio */
  int led_table = 0;
  for (i = 0; i < st_ntables && i < ST_MAX_TABLES; i++)
    if (st_tables[i] == &rbtx4927_gpioled_table)
      led_table++;
  HEGEL_ASSERT (st_alloc_calls == 1, "leds-gpio alloc x%d", st_alloc_calls);
  if (st_alloc_fail) {
    HEGEL_ASSERT (st_add_calls == 0 && st_put_calls == 0 && led_table == 0,
                  "alloc failed but add x%d put x%d table x%d", st_add_calls, st_put_calls,
                  led_table);
  } else if (st_add_fail) {
    HEGEL_ASSERT (st_put_of_alloc == 1 && st_put_calls == 1, "add failed: put x%d (of it x%d)",
                  st_put_calls, st_put_of_alloc);
    HEGEL_ASSERT (led_table == 0, "add failed but the led lookup table was added");
  } else {
    HEGEL_ASSERT (st_put_calls == 0, "device added and then put x%d", st_put_calls);
    HEGEL_ASSERT (led_table == 1, "led lookup table added x%d", led_table);
    HEGEL_ASSERT (rbtx4927_gpioled_table.dev_id
                  && strcmp (rbtx4927_gpioled_table.dev_id, "leds-gpio.0") == 0,
                  "led table dev_id %s", rbtx4927_gpioled_table.dev_id
                  ? rbtx4927_gpioled_table.dev_id : "(null)");
    const struct gpio_led_platform_data * pd = st_alloc_dev.dev.platform_data;
    HEGEL_ASSERT (pd && pd->num_leds == 2 && pd->leds, "led platform data wrong");
  }

  /* arch_init: gpio */
  HEGEL_ASSERT (st_gpiod_get == 1, "gpiod_get x%d", st_gpiod_get);
  HEGEL_ASSERT (st_gpiod_put == st_gpiod_get_ok, "gpiod got %d, put %d", st_gpiod_get_ok,
                st_gpiod_put);
  HEGEL_ASSERT (st_sio_init == 1, "sio init x%d", st_sio_init);
  HEGEL_ASSERT (st_gpio_init == 1, "gpio init x%d", st_gpio_init);
  unsigned long pio = is4937_arch ? (unsigned long) (TX4938_PIO_REG & 0xfffffffffULL)
                                  : (unsigned long) (TX4927_PIO_REG & 0xfffffffffULL);
  unsigned npio = is4937_arch ? TX4938_NUM_PIO : TX4927_NUM_PIO;
  HEGEL_ASSERT (st_gpio_init_base == pio && st_gpio_init_num == npio,
                "gpio init base 0x%lx num %u, expected 0x%lx %u", st_gpio_init_base,
                st_gpio_init_num, pio, npio);
  int found_sio = 0;
  for (i = 0; i < st_ntables && i < ST_MAX_TABLES; i++)
    if (st_tables[i] == &sio_gpio_table)
      found_sio++;
  HEGEL_ASSERT (found_sio == 1, "sio gpio lookup table added x%d", found_sio);
}

int main (void)
{
  hegel_run_test_n (test_setup_devices, 500);
  return 0;
}
