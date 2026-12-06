/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* H10.c: definitions for the comedi core functions (drivers.c, range.c,
** comedi_buf.c, comedi_fops.c, comedi_pci.c, 8255.c) that the board
** drivers declare through the real comedi headers.  Include this ONCE per
** test, after the driver .c.  None of them is exercised by a property:
** they exist so the attach / interrupt paths link.
**
** Define H10C_WITH_8254_C before including when the test also #includes
** drivers/comedi/drivers/comedi_8254.c (then the real 8254 helpers are
** used, and only the range table it needs comes from here). */
#ifndef H10C_COMEDI_STUBS_H
#define H10C_COMEDI_STUBS_H

#include <linux/comedi/comedidev.h>
#include <linux/comedi/comedi_pci.h>
#include <linux/comedi/comedi_8254.h>
#include <linux/comedi/comedi_8255.h>

/* ---- range tables (range.c) ---- */
const struct comedi_lrange range_bipolar10 = { 1, { BIP_RANGE(10) } };
const struct comedi_lrange range_bipolar5 = { 1, { BIP_RANGE(5) } };
const struct comedi_lrange range_bipolar2_5 = { 1, { BIP_RANGE(2.5) } };
const struct comedi_lrange range_unipolar10 = { 1, { UNI_RANGE(10) } };
const struct comedi_lrange range_unipolar5 = { 1, { UNI_RANGE(5) } };
const struct comedi_lrange range_unipolar2_5 = { 1, { UNI_RANGE(2.5) } };
const struct comedi_lrange range_0_20mA = { 1, { RANGE_mA(0, 20) } };
const struct comedi_lrange range_4_20mA = { 1, { RANGE_mA(4, 20) } };
const struct comedi_lrange range_0_32mA = { 1, { RANGE_mA(0, 32) } };
const struct comedi_lrange range_unknown = { 1, { { 0, 1000000, UNIT_none } } };

/* ---- comedi_fops.c / drivers.c ---- */
void comedi_event (struct comedi_device *dev, struct comedi_subdevice *s) { }
struct comedi_device *comedi_dev_get_from_minor (unsigned int minor) { return NULL; }
int comedi_dev_put (struct comedi_device *dev) { return 0; }
bool comedi_is_subdevice_running (struct comedi_subdevice *s) { return false; }
bool comedi_get_is_subdevice_running (struct comedi_subdevice *s) { return false; }
void comedi_put_is_subdevice_running (struct comedi_subdevice *s) { }
void *comedi_alloc_spriv (struct comedi_subdevice *s, size_t size) { return NULL; }
void comedi_set_spriv_auto_free (struct comedi_subdevice *s) { }
int comedi_check_chanlist (struct comedi_subdevice *s, int n, unsigned int *chanlist)
{
  return 0;
}
int comedi_set_hw_dev (struct comedi_device *dev, struct device *hw_dev) { return 0; }
unsigned int comedi_buf_write_alloc (struct comedi_subdevice *s, unsigned int n) { return 0; }
unsigned int comedi_buf_write_free (struct comedi_subdevice *s, unsigned int n) { return 0; }
unsigned int comedi_buf_read_n_available (struct comedi_subdevice *s) { return 0; }
unsigned int comedi_buf_read_alloc (struct comedi_subdevice *s, unsigned int n) { return 0; }
unsigned int comedi_buf_read_free (struct comedi_subdevice *s, unsigned int n) { return 0; }
unsigned int comedi_buf_write_samples (struct comedi_subdevice *s, const void *data,
                                       unsigned int nsamples) { return 0; }
unsigned int comedi_buf_read_samples (struct comedi_subdevice *s, void *data,
                                      unsigned int nsamples) { return 0; }
int comedi_timeout (struct comedi_device *dev, struct comedi_subdevice *s,
                    struct comedi_insn *insn,
                    int (*cb)(struct comedi_device *dev, struct comedi_subdevice *s,
                              struct comedi_insn *insn, unsigned long context),
                    unsigned long context) { return -ETIMEDOUT; }
unsigned int comedi_handle_events (struct comedi_device *dev, struct comedi_subdevice *s)
{
  return 0;
}
int comedi_dio_insn_config (struct comedi_device *dev, struct comedi_subdevice *s,
                            struct comedi_insn *insn, unsigned int *data,
                            unsigned int mask) { return -EINVAL; }
unsigned int comedi_dio_update_state (struct comedi_subdevice *s, unsigned int *data)
{
  return 0;
}
unsigned int comedi_bytes_per_scan_cmd (struct comedi_subdevice *s, struct comedi_cmd *cmd)
{
  return 0;
}
unsigned int comedi_bytes_per_scan (struct comedi_subdevice *s) { return 0; }
unsigned int comedi_nscans_left (struct comedi_subdevice *s, unsigned int nscans)
{
  return nscans;
}
unsigned int comedi_nsamples_left (struct comedi_subdevice *s, unsigned int nsamples)
{
  return nsamples;
}
void comedi_inc_scan_progress (struct comedi_subdevice *s, unsigned int num_bytes) { }
void *comedi_alloc_devpriv (struct comedi_device *dev, size_t size) { return NULL; }
int comedi_alloc_subdevices (struct comedi_device *dev, int num_subdevices) { return -ENOMEM; }
int comedi_alloc_subdev_readback (struct comedi_subdevice *s) { return -ENOMEM; }
int comedi_readback_insn_read (struct comedi_device *dev, struct comedi_subdevice *s,
                               struct comedi_insn *insn, unsigned int *data) { return 0; }
int comedi_load_firmware (struct comedi_device *dev, struct device *hw_dev, const char *name,
                          int (*cb)(struct comedi_device *dev, const u8 *data, size_t size,
                                    unsigned long context),
                          unsigned long context) { return -EINVAL; }
int __comedi_check_request_region (struct comedi_device *dev, unsigned long start,
                                   unsigned long len, unsigned long minstart,
                                   unsigned long maxend, unsigned long minalign)
{
  return -EIO;
}
int comedi_check_request_region (struct comedi_device *dev, unsigned long start,
                                 unsigned long len, unsigned long minstart,
                                 unsigned long maxend, unsigned long minalign)
{
  return -EIO;
}
void comedi_legacy_detach (struct comedi_device *dev) { }
int comedi_auto_config (struct device *hardware_device, struct comedi_driver *driver,
                        unsigned long context) { return -EINVAL; }
void comedi_auto_unconfig (struct device *hardware_device) { }
int comedi_driver_register (struct comedi_driver *driver) { return 0; }
void comedi_driver_unregister (struct comedi_driver *driver) { }

/* ---- comedi_pci.c ---- */
struct pci_dev *comedi_to_pci_dev (struct comedi_device *dev) { return NULL; }
int comedi_pci_enable (struct comedi_device *dev) { return -ENODEV; }
void comedi_pci_disable (struct comedi_device *dev) { }
void comedi_pci_detach (struct comedi_device *dev) { }
int comedi_pci_auto_config (struct pci_dev *pcidev, struct comedi_driver *driver,
                            unsigned long context) { return -ENODEV; }
void comedi_pci_auto_unconfig (struct pci_dev *pcidev) { }
int comedi_pci_driver_register (struct comedi_driver *comedi_driver,
                                struct pci_driver *pci_driver) { return 0; }
void comedi_pci_driver_unregister (struct comedi_driver *comedi_driver,
                                   struct pci_driver *pci_driver) { }

/* ---- 8255.c (CONFIG_HAS_IOPORT is off: subdev_8255_io_init is inline) ---- */
int subdev_8255_mm_init (struct comedi_device *dev, struct comedi_subdevice *s,
                         unsigned long regbase) { return -ENODEV; }
int subdev_8255_cb_init (struct comedi_device *dev, struct comedi_subdevice *s,
                         int (*io)(struct comedi_device *dev, int dir, int port, int data,
                                   unsigned long context),
                         unsigned long context) { return -ENODEV; }
unsigned long subdev_8255_regbase (struct comedi_subdevice *s) { return 0; }

/* ---- comedi_8254.c, unless the test compiles the real one ---- */
#ifndef H10C_WITH_8254_C
unsigned int comedi_8254_status (struct comedi_8254 *i8254, unsigned int counter) { return 0; }
unsigned int comedi_8254_read (struct comedi_8254 *i8254, unsigned int counter) { return 0; }
void comedi_8254_write (struct comedi_8254 *i8254, unsigned int counter, unsigned int val) { }
int comedi_8254_set_mode (struct comedi_8254 *i8254, unsigned int counter, unsigned int mode)
{
  return 0;
}
int comedi_8254_load (struct comedi_8254 *i8254, unsigned int counter, unsigned int val,
                      unsigned int mode) { return 0; }
void comedi_8254_pacer_enable (struct comedi_8254 *i8254, unsigned int counter1,
                               unsigned int counter2, bool enable) { }
void comedi_8254_update_divisors (struct comedi_8254 *i8254) { }
void comedi_8254_cascade_ns_to_timer (struct comedi_8254 *i8254, unsigned int *nanosec,
                                      unsigned int flags) { }
void comedi_8254_ns_to_timer (struct comedi_8254 *i8254, unsigned int *nanosec,
                              unsigned int flags) { }
void comedi_8254_set_busy (struct comedi_8254 *i8254, unsigned int counter, bool busy) { }
void comedi_8254_subdevice_init (struct comedi_subdevice *s, struct comedi_8254 *i8254) { }
struct comedi_8254 *comedi_8254_mm_alloc (void __iomem *mmio, unsigned int osc_base,
                                          unsigned int iosize, unsigned int regshift)
{
  return ERR_PTR (-ENODEV);
}
#endif

/* ---- helpers for the tests: a pacer whose register writes go nowhere ---- */
#ifdef H10C_WITH_8254_C
static unsigned int h10c_null_iocb (struct comedi_8254 *i8254, int dir, unsigned int reg,
                                    unsigned int val)
{
  (void)i8254; (void)dir; (void)reg; (void)val;
  return 0;
}
#endif

/* A zeroed 8254 state with the given oscillator period (ns).  With the
** real comedi_8254.c its iocb is a no-op callback, so set_mode / write
** are harmless. */
static inline void h10c_pacer_init (struct comedi_8254 *p, unsigned int osc_base)
{
  memset (p, 0, sizeof (*p));
#ifdef H10C_WITH_8254_C
  p->iocb = h10c_null_iocb;
#endif
  p->iosize = I8254_IO8;
  p->osc_base = osc_base;
}

#endif /* H10C_COMEDI_STUBS_H */
