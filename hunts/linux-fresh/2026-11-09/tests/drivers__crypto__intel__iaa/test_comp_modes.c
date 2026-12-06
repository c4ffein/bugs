/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (model, from the kernel-doc of add_iaa_compression_mode /
** remove_iaa_compression_mode and the comment above them: "compression
** modes must be added before any device is added, and removed after all
** devices have been removed"):
**   - add puts the mode in the first free slot, with private copies of its
**     tables, and returns 0; with no free slot, or an allocation failing,
**     it returns an error and changes nothing; with a device bound it
**     returns -EBUSY;
**   - remove drops the first mode of that name, and does nothing while a
**     device is bound;
**   - a device bound while modes exist gets one AECS record per mode,
**     holding that mode's tables, and the mode's init callback ran once;
**     unbinding calls each mode's free callback once per record;
**   - when every mode is removed and nothing is bound, nothing is left
**     allocated. */
#include "iaa_harness.h"

static const char *const names[] = { "fixed", "a", "b" };

static struct { bool used; int name; int ll_n, d_n; u32 ll[286], d[30]; } m_slot[IAA_COMP_MODES_MAX];
static int n_init_calls, n_free_calls;

static int cb_init (struct iaa_device_compression_mode *m) { (void) m; n_init_calls++; return 0; }
static int cb_free (struct iaa_device_compression_mode *m) { (void) m; n_free_calls++; return 0; }

static void check_registry (void)
{
  int i;
  for (i = 0; i < IAA_COMP_MODES_MAX; i++) {
    struct iaa_compression_mode *m = iaa_compression_modes[i];
    if (!m_slot[i].used) {
      HEGEL_ASSERT (m == NULL, "slot %d holds '%s', model empty", i, m ? m->name : "");
      continue;
    }
    HEGEL_ASSERT (m != NULL, "slot %d empty, model '%s'", i, names[m_slot[i].name]);
    HEGEL_ASSERT (!strcmp (m->name, names[m_slot[i].name]), "slot %d name '%s', model '%s'",
                  i, m->name, names[m_slot[i].name]);
    if (i == 0 && m_slot[i].ll_n < 0)
      continue;   /* the module's own "fixed" mode */
    HEGEL_ASSERT (m->ll_table_size == (m_slot[i].ll_n ? m_slot[i].ll_n * 4 : 0),
                  "slot %d ll size %d", i, m->ll_table_size);
    HEGEL_ASSERT (m_slot[i].ll_n == 0 ||
                  memcmp (m->ll_table, m_slot[i].ll, (size_t) m_slot[i].ll_n * 4) == 0,
                  "slot %d ll table differs", i);
    HEGEL_ASSERT (m_slot[i].d_n == 0 ||
                  memcmp (m->d_table, m_slot[i].d, (size_t) m_slot[i].d_n * 4) == 0,
                  "slot %d d table differs", i);
  }
}

static void test_modes (hegel_testcase *tc)
{
  int nwq[1] = { 1 }, maxw[1] = { 1 };
  int i, k, nops, binds = 0;
  bool bound = false;
  char note[160];

  h_tc = tc;
  h_fixed_topology (2, 1);
  h_platform (1, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  memset (m_slot, 0, sizeof m_slot);
  m_slot[0].used = true;
  m_slot[0].name = 0;
  m_slot[0].ll_n = -1;   /* not tracked: fixed tables are test_fixed_tables.c's */
  check_registry ();

  nops = hegel_draw_int (tc, 1, 16);
  for (i = 0; i < nops; i++) {
    int op = hegel_draw_int (tc, 0, 3);
    if (op == 0) {   /* add */
      int name = hegel_draw_int (tc, 0, 2);
      int ll_n = hegel_draw_int (tc, 0, 286), d_n = hegel_draw_int (tc, 0, 30);
      int fail = hegel_draw_int (tc, 0, 4) == 0 ? hegel_draw_int (tc, 0, 3) : -1;
      u32 ll[286], d[30];
      int free_slot = -1, ret;
      long live_before = kshim_live_allocs;
      for (k = 0; k < ll_n; k++)
        ll[k] = (u32) hegel_draw_int (tc, 0, 0x7ffff);
      for (k = 0; k < d_n; k++)
        d[k] = (u32) hegel_draw_int (tc, 0, 0x7ffff);
      for (k = 0; k < IAA_COMP_MODES_MAX; k++)
        if (!m_slot[k].used) {
          free_slot = k;
          break;
        }
      snprintf (note, sizeof note, "add '%s' ll=%d d=%d fail_at=%d%s", names[name], ll_n, d_n,
                fail, bound ? " (bound)" : "");
      hegel_note (tc, note);
      kshim_failable_calls = 0;
      kshim_fail_at = fail;
      ret = add_iaa_compression_mode (names[name], ll_n ? ll : NULL, ll_n * 4,
                                      d_n ? d : NULL, d_n * 4, cb_init, cb_free);
      kshim_fail_at = -1;
      if (bound)
        HEGEL_ASSERT (ret == -EBUSY, "add while bound returned %d", ret);
      else if (fail >= 0 && fail < 1 + 1 + (ll_n > 0) + (d_n > 0))
        HEGEL_ASSERT (ret < 0, "add with allocation %d failing returned %d", fail, ret);
      else if (free_slot < 0)
        HEGEL_ASSERT (ret < 0, "add with no free slot returned %d", ret);
      else {
        HEGEL_ASSERT (ret == 0, "add returned %d", ret);
        m_slot[free_slot].used = true;
        m_slot[free_slot].name = name;
        m_slot[free_slot].ll_n = ll_n;
        m_slot[free_slot].d_n = d_n;
        memcpy (m_slot[free_slot].ll, ll, sizeof ll);
        memcpy (m_slot[free_slot].d, d, sizeof d);
      }
      if (ret != 0)
        HEGEL_ASSERT (kshim_live_allocs == live_before, "failed add leaked %ld allocations",
                      kshim_live_allocs - live_before);
    } else if (op == 1) {   /* remove */
      int name = hegel_draw_int (tc, 0, 2);
      snprintf (note, sizeof note, "remove '%s'%s", names[name], bound ? " (bound)" : "");
      hegel_note (tc, note);
      remove_iaa_compression_mode (names[name]);
      if (!bound)
        for (k = 0; k < IAA_COMP_MODES_MAX; k++)
          if (m_slot[k].used && m_slot[k].name == name) {
            m_slot[k].used = false;
            break;
          }
    } else if (op == 2 && !bound && binds == 0) {   /* bind (once: see test_wq_lifecycle.c) */
      int expect_inits = 0, ret;
      n_init_calls = 0;
      for (k = 0; k < IAA_COMP_MODES_MAX; k++)
        if (m_slot[k].used && !(k == 0 && m_slot[k].ll_n < 0))
          expect_inits++;
      hegel_note (tc, "bind 0.0");
      ret = h_probe (0, 0);
      HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
      bound = true;
      binds++;
      HEGEL_ASSERT (n_init_calls == expect_inits, "%d init callbacks for %d modes",
                    n_init_calls, expect_inits);
      {
        struct iaa_device *dev = list_first_entry (&iaa_devices, struct iaa_device, list);
        for (k = 0; k < IAA_COMP_MODES_MAX; k++) {
          struct iaa_device_compression_mode *dm = dev->compression_modes[k];
          if (!m_slot[k].used) {
            HEGEL_ASSERT (dm == NULL, "device has a record for empty slot %d", k);
            continue;
          }
          HEGEL_ASSERT (dm != NULL, "device has no record for mode slot %d", k);
          HEGEL_ASSERT (!strcmp (dm->name, names[m_slot[k].name]), "record %d name", k);
          if (m_slot[k].ll_n > 0)
            HEGEL_ASSERT (memcmp (dm->aecs_comp_table->ll_sym, m_slot[k].ll,
                                  (size_t) m_slot[k].ll_n * 4) == 0, "record %d ll_sym", k);
          if (m_slot[k].d_n > 0)
            HEGEL_ASSERT (memcmp (dm->aecs_comp_table->d_sym, m_slot[k].d,
                                  (size_t) m_slot[k].d_n * 4) == 0, "record %d d_sym", k);
        }
      }
    } else if (op == 3 && bound) {   /* unbind */
      int expect_frees = 0;
      n_free_calls = 0;
      for (k = 0; k < IAA_COMP_MODES_MAX; k++)
        if (m_slot[k].used && !(k == 0 && m_slot[k].ll_n < 0))
          expect_frees++;
      hegel_note (tc, "unbind 0.0");
      h_remove (0, 0);
      bound = false;
      HEGEL_ASSERT (n_free_calls == expect_frees, "%d free callbacks for %d device records",
                    n_free_calls, expect_frees);
    }
    check_registry ();
  }

  if (bound)
    h_remove (0, 0);
  for (k = 0; k < 3; k++) {
    remove_iaa_compression_mode (names[k]);
    remove_iaa_compression_mode (names[k]);
  }
  for (k = 0; k < IAA_COMP_MODES_MAX; k++)
    HEGEL_ASSERT (iaa_compression_modes[k] == NULL, "slot %d still used", k);
  HEGEL_ASSERT (kshim_live_allocs == 0, "%ld allocations left with no mode and no device",
                kshim_live_allocs);
  HEGEL_ASSERT (kshim_live_coherent == 0, "%ld coherent buffers left", kshim_live_coherent);
}

int main (void)
{
  h_run (test_modes, 800);
  return 0;
}
