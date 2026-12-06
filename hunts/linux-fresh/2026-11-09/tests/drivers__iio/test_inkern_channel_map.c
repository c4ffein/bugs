/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: the board-file channel map registry of inkern.c, driven by a
** random sequence of operations and checked against a plain array:
**   iio_map_array_register(prov, maps)   appends every map (in order)
**   iio_map_array_unregister(prov)       drops all of prov's maps; 0 if it
**                                        had any, else -ENODEV
**   iio_channel_get(dev|NULL, name|NULL) the FIRST map whose consumer device
**     (when dev is given) and consumer channel (when name is given) match;
**     -ENODEV if none; its adc_channel_label must name a provider channel
**     (datasheet_name), else -EINVAL
**   iio_channel_get_all(dev)             every map of that consumer device,
**     in order, NULL-terminated, consumer_data copied; -ENODEV if none,
**     -EINVAL if any label is unknown
** No firmware node is present, so the fwnode paths fall through to the map
** list, as on a board-file system.
**
**   run 1: every map has a consumer channel name           -> green
**   run 2: some maps leave consumer_channel NULL (as
**     sun4i-gpadc-iio.c does: IIO_MAP("temp_adc", "iio_hwmon.0", NULL))
**     Suspect: iio_channel_get_sys() strcmp()s a requested channel name
**     against map->consumer_channel without a NULL check, so a lookup by
**     channel name crashes when it reaches such a map (dev == NULL, or the
**     same consumer device).  Property: no crash, and a map without a
**     consumer channel never matches a named lookup.  Expected red. */
#include <stdlib.h>
#include <string.h>
#include "inkern_gen.h"

#define NPROV 3
#define MAXMAPS 32

static const char * consumers[] = { "c0", "c1", "c2" };
static const char * cchans[] = { "vbat", "temp", "vbus" };
static const char * labels[] = { "ain0", "ain1", "ain2", "nope" };

struct mentry { int prov; const struct iio_map * map; };

static void check (hegel_testcase * tc, int allow_null_cchan)
{
  struct prov_dev * prov[NPROV];
  struct iio_map * maps = hegel_alloc (tc, sizeof (*maps) * MAXMAPS * 2);
  struct mentry model[MAXMAPS * 2];
  int nmodel = 0, used = 0;
  struct device cdev[3] = { { 0 } };
  int nops = hegel_draw_int (tc, 1, 20);
  char note[160];

  for (int i = 0; i < 3; i++) cdev[i].kshim_name = (char *)consumers[i];
  for (int p = 0; p < NPROV; p++) {
    prov[p] = prov_new ();
    prov[p]->op.indio_dev.num_channels = 3;
    for (int c = 0; c < 3; c++) prov[p]->chans[c].datasheet_name = labels[c];
  }

  for (int op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 3);
    hegel_start_span (tc, hegel_label ("iio.mapop"));
    if (kind == 0 && used < MAXMAPS) {                  /* register */
      int p = hegel_draw_int (tc, 0, NPROV - 1);
      int n = hegel_draw_int (tc, 0, 3), ret;
      struct iio_map * arr = &maps[used];          /* used + n + 1 <= MAXMAPS + 4 */
      for (int k = 0; k < n; k++) {
        arr[k].adc_channel_label = labels[hegel_draw_int (tc, 0, 3)];
        arr[k].consumer_dev_name = consumers[hegel_draw_int (tc, 0, 2)];
        arr[k].consumer_channel = (allow_null_cchan && hegel_draw_int (tc, 0, 2) == 0)
                                  ? NULL : cchans[hegel_draw_int (tc, 0, 2)];
        arr[k].consumer_data = (void *)(uintptr_t)(0x1000 + used + k);
      }
      arr[n].consumer_dev_name = NULL;
      snprintf (note, sizeof note, "op %d: register prov %d, %d maps", op, p, n);
      hegel_note (tc, note);
      ret = iio_map_array_register (&prov[p]->op.indio_dev, arr);
      HEGEL_ASSERT (ret == 0, "register returned %d", ret);
      for (int k = 0; k < n; k++) model[nmodel++] = (struct mentry){ p, &arr[k] };
      used += n + 1;
    } else if (kind == 1) {                             /* unregister */
      int p = hegel_draw_int (tc, 0, NPROV - 1), had = 0, ret, j = 0;
      for (int i = 0; i < nmodel; i++) {
        if (model[i].prov == p) had = 1;
        else model[j++] = model[i];
      }
      nmodel = j;
      snprintf (note, sizeof note, "op %d: unregister prov %d", op, p);
      hegel_note (tc, note);
      ret = iio_map_array_unregister (&prov[p]->op.indio_dev);
      HEGEL_ASSERT (ret == (had ? 0 : -ENODEV), "unregister prov %d: %d (had maps: %d)", p, ret, had);
    } else if (kind == 2) {                             /* channel_get */
      int di = hegel_draw_int (tc, -1, 2), ci = hegel_draw_int (tc, -1, 2);
      const char * dname = di >= 0 ? consumers[di] : NULL, * cname = ci >= 0 ? cchans[ci] : NULL;
      struct iio_channel * ch;
      int found = -1;
      long want;
      for (int i = 0; i < nmodel && found < 0; i++) {
        const struct iio_map * m = model[i].map;
        if (dname && strcmp (dname, m->consumer_dev_name)) continue;
        if (cname && (!m->consumer_channel || strcmp (cname, m->consumer_channel))) continue;
        found = i;
      }
      if (!dname && !cname) want = -ENODEV;
      else if (found < 0) want = -ENODEV;
      else if (strcmp (model[found].map->adc_channel_label, "nope") == 0) want = -EINVAL;
      else want = 0;
      snprintf (note, sizeof note, "op %d: channel_get(%s, %s), model %ld", op,
                dname ? dname : "NULL", cname ? cname : "NULL", want);
      hegel_note (tc, note);
      ch = iio_channel_get (di >= 0 ? &cdev[di] : NULL, cname);
      if (want) {
        HEGEL_ASSERT (IS_ERR (ch) && PTR_ERR (ch) == want, "channel_get: %p, model %ld", (void *)ch, want);
      } else {
        const struct iio_map * m = model[found].map;
        HEGEL_ASSERT (!IS_ERR_OR_NULL (ch), "channel_get failed: %ld", PTR_ERR (ch));
        HEGEL_ASSERT (ch->indio_dev == &prov[model[found].prov]->op.indio_dev,
                      "channel_get picked the wrong provider");
        HEGEL_ASSERT (ch->channel && strcmp (ch->channel->datasheet_name, m->adc_channel_label) == 0,
                      "channel_get picked channel %s, want %s",
                      ch->channel ? ch->channel->datasheet_name : "NULL", m->adc_channel_label);
        iio_channel_release (ch);
      }
    } else {                                            /* channel_get_all */
      int di = hegel_draw_int (tc, 0, 2), cnt = 0, bad = 0;
      struct iio_channel * all;
      for (int i = 0; i < nmodel; i++)
        if (!strcmp (consumers[di], model[i].map->consumer_dev_name)) {
          cnt++;
          if (!strcmp (model[i].map->adc_channel_label, "nope")) bad = 1;
        }
      snprintf (note, sizeof note, "op %d: channel_get_all(%s): %d maps%s", op, consumers[di],
                cnt, bad ? " (one unknown label)" : "");
      hegel_note (tc, note);
      all = iio_channel_get_all (&cdev[di]);
      if (!cnt) {
        HEGEL_ASSERT (IS_ERR (all) && PTR_ERR (all) == -ENODEV, "get_all with no map: %ld", PTR_ERR (all));
      } else if (bad) {
        HEGEL_ASSERT (IS_ERR (all) && PTR_ERR (all) == -EINVAL, "get_all with a bad label: %ld",
                      PTR_ERR (all));
      } else {
        int k = 0;
        HEGEL_ASSERT (!IS_ERR_OR_NULL (all), "get_all failed: %ld", PTR_ERR (all));
        for (int i = 0; i < nmodel; i++) {
          const struct iio_map * m = model[i].map;
          if (strcmp (consumers[di], m->consumer_dev_name)) continue;
          HEGEL_ASSERT (all[k].indio_dev == &prov[model[i].prov]->op.indio_dev
                        && all[k].data == m->consumer_data
                        && all[k].channel && !strcmp (all[k].channel->datasheet_name, m->adc_channel_label),
                        "get_all entry %d differs from map %d", k, i);
          k++;
        }
        HEGEL_ASSERT (all[k].indio_dev == NULL, "get_all array not terminated after %d", k);
        iio_channel_release_all (all);
      }
    }
    hegel_stop_span (tc, 0);
  }
  for (int p = 0; p < NPROV; p++) {
    iio_map_array_unregister (&prov[p]->op.indio_dev);
    free (prov[p]);
  }
}

static void test_named (hegel_testcase * tc) { check (tc, 0); }
static void test_null_cchan (hegel_testcase * tc) { check (tc, 1); }

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_named, 1500);
  r |= hegel_run_test_result_n (test_null_cchan, 1000);
  return r;
}
