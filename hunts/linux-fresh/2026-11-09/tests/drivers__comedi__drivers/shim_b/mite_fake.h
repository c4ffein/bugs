/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Test harness for drivers/comedi/drivers/mite.c, included by each
** test_mite_*.c AFTER the kernel file: a fake PCI device whose BAR 0 (the
** MITE registers) and BAR 1 are heap buffers, a comedi device/subdevice
** with an async buffer, and register accessors. */
#ifndef MITE_FAKE_H
#define MITE_FAKE_H

static struct device mf_class_dev;
static struct pci_dev mf_pci;
static struct comedi_device mf_cdev;
static struct comedi_subdevice mf_sub;
static struct comedi_async mf_async;
static unsigned char *mf_bar0, *mf_bar1;

static u32 mf_reg (unsigned int off)
{
  return readl (mf_bar0 + off);
}

static void mf_set_reg (unsigned int off, u32 v)
{
  writel (v, mf_bar0 + off);
}

/* Reset the fake device.  csigr is what the chip-signature register reads. */
static void mf_reset (u32 csigr)
{
  free (mf_bar0);
  free (mf_bar1);
  mf_bar0 = calloc (1, SHIM_B_BAR_SIZE);
  mf_bar1 = calloc (1, SHIM_B_BAR_SIZE);
  memset (&mf_pci, 0, sizeof mf_pci);
  memset (&mf_cdev, 0, sizeof mf_cdev);
  memset (&mf_sub, 0, sizeof mf_sub);
  memset (&mf_async, 0, sizeof mf_async);
  mf_pci.bar[0] = mf_bar0;
  mf_pci.bar[1] = mf_bar1;
  mf_pci.bar_start[1] = 0xf0000000u;
  mf_pci.bar_len[1] = 0x1000;
  shim_b_pcidev = &mf_pci;
  mf_cdev.class_dev = &mf_class_dev;
  mf_sub.device = &mf_cdev;
  mf_sub.async = &mf_async;
  writel (csigr, mf_bar0 + MITE_CSIGR);
}

/* A comedi async buffer of n_pages pages with distinct page bus addresses. */
static void mf_buffer (unsigned int n_pages)
{
  struct comedi_buf_map *map = calloc (1, sizeof *map);
  unsigned int i;

  map->n_pages = n_pages;
  map->page_list = calloc (n_pages ? n_pages : 1, sizeof *map->page_list);
  for (i = 0; i < n_pages; i++)
    map->page_list[i].dma_addr = 0x40000000u + (dma_addr_t)i * 0x3000u;
  mf_async.buf_map = map;
  mf_async.prealloc_bufsz = n_pages << PAGE_SHIFT;
}

static void mf_buffer_free (void)
{
  if (mf_async.buf_map) {
    free (mf_async.buf_map->page_list);
    free (mf_async.buf_map);
    mf_async.buf_map = NULL;
  }
}

#endif /* MITE_FAKE_H */
