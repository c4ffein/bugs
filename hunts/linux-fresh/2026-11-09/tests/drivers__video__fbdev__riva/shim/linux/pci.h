/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/pci.h>: a fake PCI topology whose config
** space the tests fill (riva_fake_pci[devfn], domain 0, bus 0). */
#ifndef RIVA_SHIM_PCI_H
#define RIVA_SHIM_PCI_H
#include <linux/kernel.h>

struct pci_bus { int domain; };
struct pci_dev {
  struct pci_bus *bus;
  u32 cfg[64];                    /* 256 bytes of config space */
  int refs;
};

static struct pci_bus riva_fake_bus;
static struct pci_dev riva_fake_pci[8];

static inline int pci_domain_nr (struct pci_bus *bus) { return bus->domain; }

static inline struct pci_dev *pci_get_domain_bus_and_slot (int domain, unsigned int bus,
                                                           unsigned int devfn)
{
  struct pci_dev *d = &riva_fake_pci[devfn & 7];
  (void) domain; (void) bus;
  d->bus = &riva_fake_bus;
  d->refs++;
  return d;
}

static inline void pci_dev_put (struct pci_dev *dev) { if (dev) dev->refs--; }

static inline int pci_read_config_dword (const struct pci_dev *dev, int where, u32 *val)
{
  *val = dev->cfg[(where / 4) & 63];
  return 0;
}
#endif
