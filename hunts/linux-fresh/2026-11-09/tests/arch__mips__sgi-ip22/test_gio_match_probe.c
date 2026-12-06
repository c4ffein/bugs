/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* GIO bus glue in arch/mips/sgi-ip22/ip22-gio.c: matching, probing, sysfs.
**
** Properties:
**   - gio_bus_match(dev, drv) is true iff the driver's id table (terminated by
**     id 0xff) contains the device id;
**   - gio_device_probe returns -ENODEV without a probe callback or without a
**     match; otherwise it calls probe exactly once with the device and the
**     FIRST matching table entry, and returns probe's result;
**   - gio_device_shutdown (bound) calls shutdown iff non-NULL;
**     gio_device_remove calls remove iff non-NULL;
**   - modalias / id / name attributes print "gio:%x\n", "%x\n", "%s\n", and the
**     uevent carries the same MODALIAS as the modalias attribute;
**   - gio_register_driver keeps an explicit driver.name, defaults it to
**     drv->name otherwise, and puts the driver on the gio bus;
**   - gio_dev_get / gio_dev_put balance the refcount, NULL in -> NULL out. */
#include "gio_sim.h"

#define MAX_IDS 8

static int probe_calls, remove_calls, shutdown_calls, probe_rc;
static struct gio_device *probe_dev;
static const struct gio_device_id *probe_match;

static int fake_probe (struct gio_device *d, const struct gio_device_id *m)
{
  probe_calls++;
  probe_dev = d;
  probe_match = m;
  return probe_rc;
}
static void fake_remove (struct gio_device *d) { remove_calls++; }
static void fake_shutdown (struct gio_device *d) { shutdown_calls++; }

static void test_match_probe (hegel_testcase *tc)
{
  struct gio_device_id ids[MAX_IDS + 1];
  struct gio_driver drv;
  struct gio_device *gd;
  int n, i, first = -1, has_probe, has_remove, has_shutdown, rc, bound;
  char buf[PAGE_SIZE], want[64], note[160];
  struct kobj_uevent_env env;

  sim_reset ();
  probe_calls = remove_calls = shutdown_calls = 0;
  probe_dev = NULL;
  probe_match = NULL;

  gd = calloc (1, sizeof *gd);         /* freed by gio_release_dev */
  gd->id.id = (u8) hegel_draw_int (tc, 0, 0xfe);
  gd->name = "devname";
  n = hegel_draw_int (tc, 0, MAX_IDS);
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < n; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    /* Bias toward the device id so matches (and duplicates) are common. */
    ids[i].id = hegel_draw_bool (tc) ? gd->id.id : (u8) hegel_draw_int (tc, 0, 0xfe);
    if (first < 0 && ids[i].id == gd->id.id)
      first = i;
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
  ids[n].id = 0xff;

  memset (&drv, 0, sizeof drv);
  drv.name = "fakedrv";
  drv.id_table = ids;
  has_probe = hegel_draw_bool (tc);
  has_remove = hegel_draw_bool (tc);
  has_shutdown = hegel_draw_bool (tc);
  drv.probe = has_probe ? fake_probe : NULL;
  drv.remove = has_remove ? fake_remove : NULL;
  drv.shutdown = has_shutdown ? fake_shutdown : NULL;
  probe_rc = hegel_draw_int (tc, -20, 5);
  if (hegel_draw_bool (tc))
    drv.driver.name = "explicit";
  snprintf (note, sizeof note, "dev id %x, %d ids, first match %d, probe=%d", gd->id.id, n,
            first, has_probe);
  hegel_note (tc, note);

  /* gio_register_driver */
  {
    const char *before = drv.driver.name;
    HEGEL_ASSERT (gio_register_driver (&drv) == 0, "register failed");
    HEGEL_ASSERT (drv.driver.name == (before ? before : drv.name), "driver.name not kept/defaulted");
    HEGEL_ASSERT (drv.driver.bus == &gio_bus_type, "driver not on gio bus");
  }

  HEGEL_ASSERT (gio_device_register (gd) == 0, "device register failed");
  HEGEL_ASSERT (gd->dev.bus == &gio_bus_type, "device bus");

  /* match */
  HEGEL_ASSERT ((gio_bus_match (&gd->dev, &drv.driver) != 0) == (first >= 0),
                "gio_bus_match=%d but first match index %d", gio_bus_match (&gd->dev, &drv.driver),
                first);

  /* probe */
  gd->dev.driver = &drv.driver;
  rc = gio_device_probe (&gd->dev);
  if (!has_probe || first < 0) {
    HEGEL_ASSERT (rc == -ENODEV, "probe rc %d, expected -ENODEV", rc);
    HEGEL_ASSERT (probe_calls == 0, "probe called %d times without a match", probe_calls);
  } else {
    HEGEL_ASSERT (probe_calls == 1, "probe called %d times", probe_calls);
    HEGEL_ASSERT (rc == probe_rc, "probe rc %d, callback returned %d", rc, probe_rc);
    HEGEL_ASSERT (probe_dev == gd, "probe got another device");
    HEGEL_ASSERT (probe_match == &ids[first], "probe got entry %d, first match is %d",
                  (int) (probe_match - ids), first);
  }

  /* shutdown, bound (an unbound call would make the shim's container_of
  ** offset a NULL pointer, which UBSan reports: kernel-legal, test noise) */
  bound = 1;
  gio_device_shutdown (&gd->dev);
  HEGEL_ASSERT (shutdown_calls == (bound && has_shutdown), "shutdown called %d times",
                shutdown_calls);
  gd->dev.driver = &drv.driver;
  gio_device_remove (&gd->dev);
  HEGEL_ASSERT (remove_calls == has_remove, "remove called %d times", remove_calls);

  /* sysfs + uevent */
  memset (buf, 0, sizeof buf);
  rc = dev_attr_modalias.show (&gd->dev, &dev_attr_modalias, buf);
  snprintf (want, sizeof want, "gio:%x\n", gd->id.id);
  HEGEL_ASSERT (strcmp (buf, want) == 0 && rc == (int) strlen (want), "modalias '%s'", buf);
  rc = dev_attr_id.show (&gd->dev, &dev_attr_id, buf);
  snprintf (want, sizeof want, "%x\n", gd->id.id);
  HEGEL_ASSERT (strcmp (buf, want) == 0 && rc == (int) strlen (want), "id '%s'", buf);
  rc = dev_attr_name.show (&gd->dev, &dev_attr_name, buf);
  HEGEL_ASSERT (strcmp (buf, "devname\n") == 0, "name '%s'", buf);
  memset (&env, 0, sizeof env);
  HEGEL_ASSERT (gio_bus_type.uevent (&gd->dev, &env) == 0, "uevent failed");
  snprintf (want, sizeof want, "MODALIAS=gio:%x", gd->id.id);
  HEGEL_ASSERT (strcmp (env.buf, want) == 0, "uevent '%s', expected '%s'", env.buf, want);

  /* refcounting */
  HEGEL_ASSERT (gio_dev_get (NULL) == NULL, "gio_dev_get(NULL)");
  gio_dev_put (NULL);
  HEGEL_ASSERT (gio_dev_get (gd) == gd, "gio_dev_get returned another device");
  HEGEL_ASSERT (gd->dev.kref == 2, "kref %d after get", gd->dev.kref);
  gio_dev_put (gd);
  HEGEL_ASSERT (gd->dev.kref == 1 && kshim_released == 0, "put released early");
  gio_device_unregister (gd);          /* last ref: gio_release_dev frees gd */
  HEGEL_ASSERT (kshim_released == 1, "unregister released %d times", kshim_released);
  gio_unregister_driver (&drv);
}

int main (void)
{
  return hegel_run_test_result_n (test_match_probe, 1000);
}
