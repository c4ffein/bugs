/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* iaa_harness.h — compiles drivers/crypto/intel/iaa straight from the kernel
** checkout (both .c files, one translation unit, so the static functions are
** reachable) over shim/, plus a fake platform: IAA devices with work queues,
** a cpu/node topology, and a model of what is bound.
**
** Include strategy: include-the-.c over a full shim (shim/ is first on the
** include path; uapi/linux/idxd.h is the kernel's own, via -idirafter). */
#ifndef IAA_HARNESS_H
#define IAA_HARNESS_H

#include "drivers/crypto/intel/iaa/iaa_crypto_main.c"
#include "drivers/crypto/intel/iaa/iaa_crypto_comp_fixed.c"

#define H_MAX_DEV 4
#define H_MAX_WQ  8

struct h_dev {
  struct idxd_device      idxd;
  struct pci_dev          pdev;
  struct idxd_driver_data data;
  struct idxd_wq          wq[H_MAX_WQ];
  int                     nwq;            /* wqs that exist on this device */
  bool                    bound[H_MAX_WQ]; /* model: probe succeeded, not removed */
  int                     held[H_MAX_WQ];  /* model: refs the test holds (iaa_wq_get) */
};

static struct h_dev h_devs[H_MAX_DEV];
static int h_ndev;
static hegel_testcase *h_tc;

/* Topology: ncpus possible cpus, spread over nnodes online nodes by draws
** (a node may end up with no cpu, as a memory-only node). */
static void h_draw_topology (hegel_testcase *tc, int max_cpus, int max_nodes)
{
  int c;
  kshim_nr_possible = hegel_draw_int (tc, 1, max_cpus);
  kshim_nr_online_nodes = hegel_draw_int (tc, 1, max_nodes);
  for (c = 0; c < kshim_nr_possible; c++)
    kshim_cpu_node[c] = hegel_draw_int (tc, 0, kshim_nr_online_nodes - 1);
  kshim_topology_build ();
}

static void h_fixed_topology (int ncpus, int nnodes)
{
  int c;
  kshim_nr_possible = ncpus;
  kshim_nr_online_nodes = nnodes;
  for (c = 0; c < ncpus; c++)
    kshim_cpu_node[c] = c % nnodes;
  kshim_topology_build ();
}

/* Devices: ndev IAA devices, device d has nwq[d] wqs and max_wqs[d] slots. */
static void h_platform (int ndev, const int *nwq, const int *max_wqs)
{
  int d, w;
  memset (h_devs, 0, sizeof h_devs);
  h_ndev = ndev;
  for (d = 0; d < ndev; d++) {
    struct h_dev *hd = &h_devs[d];
    hd->idxd.id = d;
    hd->idxd.pdev = &hd->pdev;
    hd->idxd.max_wqs = max_wqs[d];
    hd->idxd.state = IDXD_DEV_ENABLED;
    hd->data.type = IDXD_TYPE_IAX;
    hd->idxd.data = &hd->data;
    hd->nwq = nwq[d];
    for (w = 0; w < nwq[d]; w++) {
      struct idxd_wq *wq = &hd->wq[w];
      wq->id = w;
      wq->idxd = &hd->idxd;
      snprintf (wq->driver_name, sizeof wq->driver_name, "%s", IDXD_SUBDRIVER_NAME);
      wq->idxd_dev.type = IDXD_DEV_WQ;
      wq->idxd_dev.conf_dev.driver = &iaa_crypto_driver.drv;
    }
  }
}

static int h_module_init (void)
{
  return iaa_crypto_init_module ();
}

static int h_probe (int d, int w)
{
  int ret = iaa_crypto_probe (&h_devs[d].wq[w].idxd_dev);
  if (ret == 0)
    h_devs[d].bound[w] = true;
  return ret;
}

static void h_remove (int d, int w)
{
  iaa_crypto_remove (&h_devs[d].wq[w].idxd_dev);
  h_devs[d].bound[w] = false;
}

static int h_get (int d, int w)
{
  int ret = iaa_wq_get (&h_devs[d].wq[w]);
  if (ret == 0)
    h_devs[d].held[w]++;
  return ret;
}

static void h_put (int d, int w)
{
  int ret = iaa_wq_put (&h_devs[d].wq[w]);
  HEGEL_ASSERT (ret == 0, "iaa_wq_put on a wq we hold a ref on returned %d", ret);
  h_devs[d].held[w]--;
}

static int h_bound_count (void)
{
  int d, w, n = 0;
  for (d = 0; d < h_ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      n += h_devs[d].bound[w];
  return n;
}

static int h_devices_bound (void)
{
  int d, w, n = 0;
  for (d = 0; d < h_ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      if (h_devs[d].bound[w]) {
        n++;
        break;
      }
  return n;
}

/* Which fake wq is this? -1/-1 if none. */
static void h_locate (struct idxd_wq *wq, int *dp, int *wp)
{
  int d, w;
  for (d = 0; d < h_ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      if (&h_devs[d].wq[w] == wq) {
        *dp = d;
        *wp = w;
        return;
      }
  *dp = -1;
  *wp = -1;
}

/* The driver's bookkeeping agrees with the model of what is bound:
** - iaa_devices holds exactly one iaa_device per idxd device with a bound
**   wq, nr_iaa counts them, each n_wq is its list length;
** - every bound wq is listed exactly once, under its own device, and its
**   private pointer is its iaa_wq;
** - an unbound wq we hold no ref on has no private data left;
** - refs: iaa_wq->ref and the idxd client_count equal what we hold;
** - iaa_crypto_enabled iff something is bound. */
static void h_check_bookkeeping (void)
{
  struct iaa_device *dev;
  struct iaa_wq *iw;
  int listed = 0, ndevs = 0, d, w;
  bool seen_dev[H_MAX_DEV] = { false };

  list_for_each_entry (dev, &iaa_devices, list) {
    int n = 0, dd = -1, ww = -1;
    ndevs++;
    HEGEL_ASSERT (ndevs <= H_MAX_DEV, "iaa_devices has more entries than devices exist");
    list_for_each_entry (iw, &dev->wqs, list) {
      n++;
      HEGEL_ASSERT (n <= H_MAX_WQ, "an iaa_device lists more wqs than exist");
      h_locate (iw->wq, &dd, &ww);
      HEGEL_ASSERT (dd >= 0, "listed iaa_wq points at an unknown wq");
      HEGEL_ASSERT (h_devs[dd].bound[ww], "wq %d.%d listed but not bound", dd, ww);
      HEGEL_ASSERT (iw->iaa_device == dev, "iaa_wq %d.%d points at another iaa_device", dd, ww);
      HEGEL_ASSERT (iw->wq->idxd == dev->idxd, "wq %d.%d listed under another idxd", dd, ww);
      HEGEL_ASSERT (idxd_wq_get_private (iw->wq) == iw,
                    "wq %d.%d private is not its iaa_wq", dd, ww);
      HEGEL_ASSERT (!iw->remove, "listed wq %d.%d is marked remove", dd, ww);
      listed++;
    }
    HEGEL_ASSERT (n == dev->n_wq, "iaa_device n_wq %d but %d wqs listed", dev->n_wq, n);
    HEGEL_ASSERT (n > 0, "an iaa_device with no wq is still listed");
    if (dd >= 0) {
      HEGEL_ASSERT (!seen_dev[dd], "idxd device %d has two iaa_devices", dd);
      seen_dev[dd] = true;
    }
  }
  HEGEL_ASSERT (listed == h_bound_count (), "%d wqs listed, %d bound", listed, h_bound_count ());
  HEGEL_ASSERT ((int) nr_iaa == ndevs, "nr_iaa %u but %d iaa_devices listed", nr_iaa, ndevs);
  HEGEL_ASSERT (ndevs == h_devices_bound (), "%d iaa_devices, %d devices with a bound wq",
                ndevs, h_devices_bound ());
  HEGEL_ASSERT (iaa_crypto_enabled == (ndevs > 0), "iaa_crypto_enabled=%d with %d devices",
                iaa_crypto_enabled, ndevs);

  for (d = 0; d < h_ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++) {
      struct idxd_wq *wq = &h_devs[d].wq[w];
      struct iaa_wq *p = idxd_wq_get_private (wq);
      int held = h_devs[d].held[w];
      HEGEL_ASSERT (wq->client_count == held, "wq %d.%d client_count %d, held %d",
                    d, w, wq->client_count, held);
      if (h_devs[d].bound[w]) {
        HEGEL_ASSERT (p != NULL, "bound wq %d.%d has no iaa_wq", d, w);
        HEGEL_ASSERT (p->ref == held, "wq %d.%d ref %d, held %d", d, w, p->ref, held);
        HEGEL_ASSERT (wq->kshim_enabled, "bound wq %d.%d is not enabled", d, w);
      } else if (held == 0) {
        HEGEL_ASSERT (p == NULL, "unbound wq %d.%d with no ref still has an iaa_wq", d, w);
        HEGEL_ASSERT (!wq->kshim_enabled, "unbound wq %d.%d left enabled", d, w);
      } else {
        HEGEL_ASSERT (p != NULL && p->remove,
                      "unbound wq %d.%d with %d refs held: iaa_wq gone or not marked remove",
                      d, w, held);
        HEGEL_ASSERT (p->ref == held, "wq %d.%d ref %d, held %d", d, w, p->ref, held);
      }
    }
}

/* The per-cpu wq table, when the driver is enabled: every possible cpu has
** at least one wq, at most max_wqs, all of them bound, all from one device,
** and that device's whole wq list. */
static void h_check_wq_table (void)
{
  int cpu;
  if (!iaa_crypto_enabled)
    return;
  HEGEL_ASSERT (wq_table != NULL, "enabled with no wq table");
  for_each_possible_cpu (cpu) {
    struct wq_table_entry *e = per_cpu_ptr (wq_table, cpu);
    struct iaa_device *owner = NULL;
    int i;
    HEGEL_ASSERT (e->wqs != NULL, "cpu %d has no wq array", cpu);
    HEGEL_ASSERT (e->n_wqs >= 1, "cpu %d has no wq (requests on it fail with -ENODEV)", cpu);
    HEGEL_ASSERT (e->n_wqs <= e->max_wqs, "cpu %d n_wqs %d > max_wqs %d",
                  cpu, e->n_wqs, e->max_wqs);
    HEGEL_ASSERT (e->cur_wq >= 0 && (e->cur_wq < e->n_wqs || e->cur_wq == 0),
                  "cpu %d cur_wq %d out of [0,%d)", cpu, e->cur_wq, e->n_wqs);
    for (i = 0; i < e->n_wqs; i++) {
      int d, w;
      struct iaa_wq *iw;
      HEGEL_ASSERT (e->wqs[i] != NULL, "cpu %d slot %d empty", cpu, i);
      h_locate (e->wqs[i], &d, &w);
      HEGEL_ASSERT (d >= 0 && h_devs[d].bound[w], "cpu %d slot %d holds an unbound wq", cpu, i);
      iw = idxd_wq_get_private (e->wqs[i]);
      if (!owner)
        owner = iw->iaa_device;
      HEGEL_ASSERT (iw->iaa_device == owner, "cpu %d mixes wqs of two devices", cpu);
    }
    HEGEL_ASSERT (owner && e->n_wqs == owner->n_wq,
                  "cpu %d has %d wqs of a device with %d", cpu, e->n_wqs,
                  owner ? owner->n_wq : -1);
  }
}

/* Fork mode, n cases, every distinct failure reported; exit 1 if any. */
static void h_run (void (*fn) (hegel_testcase *), uint64_t n)
{
  hegel_run_options o;
  memset (&o, 0, sizeof o);
  o.test_cases = n;
  o.report_multiple = 1;
  if (hegel_run_test_with (fn, &o))
    exit (1);
}

#endif /* IAA_HARNESS_H */
