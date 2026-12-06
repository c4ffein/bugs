/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/comedi/comedi_pci.h>: the PCI and DMA calls mite.c
** makes.  BARs are plain heap buffers; DMA memory is calloc'd and given a
** fake, distinct 32-bit bus address. */
#ifndef SHIM_B_COMEDI_PCI_H
#define SHIM_B_COMEDI_PCI_H

#include <linux/comedi/comedidev.h>

#define SHIM_B_BAR_SIZE 0x2000

struct pci_dev {
  struct device dev;
  void *bar[2];
  resource_size_t bar_start[2];
  unsigned long bar_len[2];
};

/* the test points this at its fake PCI device before mite_attach */
static struct pci_dev *shim_b_pcidev;
static dma_addr_t shim_b_next_dma = 0x10000000u;

static inline struct pci_dev *comedi_to_pci_dev (struct comedi_device *dev)
{
  (void)dev;
  return shim_b_pcidev;
}

static inline void pci_set_master (struct pci_dev *p) { (void)p; }

static inline void __iomem *pci_ioremap_bar (struct pci_dev *p, int bar)
{
  return p->bar[bar];
}

#define pci_resource_start(p, b) ((p)->bar_start[(b)])
#define pci_resource_len(p, b)   ((p)->bar_len[(b)])

static inline void iounmap (volatile void __iomem *addr) { (void)addr; }

static inline void *dma_alloc_coherent (struct device *d, size_t size,
                                        dma_addr_t *handle, gfp_t gfp)
{
  void *p = calloc (1, size ? size : 1);

  (void)d;
  (void)gfp;
  if (p) {
    *handle = shim_b_next_dma;
    shim_b_next_dma += 0x100000u;
  }
  return p;
}

static inline void dma_free_coherent (struct device *d, size_t size, void *cpu,
                                      dma_addr_t handle)
{
  (void)d;
  (void)size;
  (void)handle;
  free (cpu);
}

#endif /* SHIM_B_COMEDI_PCI_H */
