/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: the sysfs attributes iio_device_add_channel_sysfs() creates for a
** sequence of channels, as iio_device_register_sysfs() calls it.  Per
** channel (skipped when channel < 0), in order: each set bit of
** info_mask_separate / _available, _shared_by_type / _available,
** _shared_by_dir / _available, _shared_by_all / _available gives
** "<prefix>_<postfix>[_available]" ("<postfix>" when the prefix is empty);
** a bit with no postfix (>= 32) is -EINVAL; then "label" (read_label or
** extend_name), "parent" (a parent channel), and each ext_info entry.
** A name already present is skipped for shared attributes and is -EBUSY
** for separate ones; a prefix error (bad differential, overflow) is
** returned.  The return value is the number of attributes added.
** Checked: every return value, and the final attribute list (names and
** modes: 0644 for info masks, 0444 for _available / label / parent). */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

#define MAXCH 4
#define MAXA 512

struct mattr { char name[300]; int mode; };
struct model { struct mattr a[MAXA]; int n; };

static int model_prefix (const struct iio_chan_spec * ch, int shared, char * out)
{
  const char * type = iio_chan_type_name_spec[ch->type], * dir = ch->output ? "out" : "in";
  int o = 0;
  out[0] = '\0';
  switch (shared) {
  case IIO_SHARED_BY_ALL: break;
  case IIO_SHARED_BY_DIR: o = sprintf (out, "%s", dir); break;
  case IIO_SHARED_BY_TYPE:
    o = sprintf (out, "%s_%s", dir, type);
    if (ch->differential) o += sprintf (out + o, "-%s", type);
    break;
  default:
    if (ch->differential && (!ch->indexed || ch->modified)) return -EINVAL;
    o = sprintf (out, "%s_%s", dir, type);
    if (ch->indexed) o += sprintf (out + o, "%d", ch->channel);
    if (ch->differential) o += sprintf (out + o, "-%s%d", type, ch->channel2);
    if (ch->modified) o += sprintf (out + o, "_%s", iio_modifier_names[ch->channel2]);
    if (ch->extend_name) o += sprintf (out + o, "_%s", ch->extend_name);
  }
  return o >= NAME_MAX + 1 ? -EOVERFLOW : o;
}

/* 1 added, 0 skipped (shared duplicate), <0 error */
static int model_add (struct model * m, const struct iio_chan_spec * ch, int shared,
                      const char * postfix, int mode)
{
  char pre[512], name[600];
  int r = model_prefix (ch, shared, pre);
  if (r < 0) return r;
  if (r) snprintf (name, sizeof name, "%s_%s", pre, postfix);
  else snprintf (name, sizeof name, "%s", postfix);
  for (int i = 0; i < m->n; i++)
    if (strcmp (m->a[i].name, name) == 0) return shared == IIO_SEPARATE ? -EBUSY : 0;
  if (m->n >= MAXA) abort ();
  snprintf (m->a[m->n].name, sizeof m->a[m->n].name, "%s", name);
  m->a[m->n].mode = mode;
  m->n++;
  return 1;
}

static int model_channel (struct model * m, const struct iio_chan_spec * ch, int has_read_label)
{
  const unsigned long * masks[8] = {
    &ch->info_mask_separate, &ch->info_mask_separate_available,
    &ch->info_mask_shared_by_type, &ch->info_mask_shared_by_type_available,
    &ch->info_mask_shared_by_dir, &ch->info_mask_shared_by_dir_available,
    &ch->info_mask_shared_by_all, &ch->info_mask_shared_by_all_available,
  };
  static const int sh[8] = { IIO_SEPARATE, IIO_SEPARATE, IIO_SHARED_BY_TYPE, IIO_SHARED_BY_TYPE,
                             IIO_SHARED_BY_DIR, IIO_SHARED_BY_DIR, IIO_SHARED_BY_ALL,
                             IIO_SHARED_BY_ALL };
  int count = 0, r;
  if (ch->channel < 0) return 0;
  for (int k = 0; k < 8; k++) {
    for (int b = 0; b < 64; b++) {
      char pf[80];
      if (!(*masks[k] & (1UL << b))) continue;
      if (b >= (int)ARRAY_SIZE (iio_chan_info_postfix)) return -EINVAL;
      snprintf (pf, sizeof pf, "%s%s", iio_chan_info_postfix[b], (k & 1) ? "_available" : "");
      r = model_add (m, ch, sh[k], pf, (k & 1) ? 0444 : 0644);
      if (r < 0) return r;
      count += r;
    }
  }
  if (has_read_label || ch->extend_name) {
    r = model_add (m, ch, IIO_SEPARATE, "label", 0444);
    if (r < 0) return r;
    count++;
  }
  if (ch->parent) {
    r = model_add (m, ch, IIO_SEPARATE, "parent", 0444);
    if (r < 0) return r;
    count++;
  }
  if (ch->ext_info) {
    for (const struct iio_chan_spec_ext_info * e = ch->ext_info; e->name; e++) {
      r = model_add (m, ch, e->shared, e->name, (e->read ? 0444 : 0) | (e->write ? 0200 : 0));
      if (r == 0) continue;
      if (r < 0) return r;
      count++;
    }
  }
  return count;
}

static ssize_t dummy_ext_read (struct iio_dev * d, uintptr_t p, struct iio_chan_spec const * c,
                               char * buf)
{
  return 0;
}
static ssize_t dummy_ext_write (struct iio_dev * d, uintptr_t p, struct iio_chan_spec const * c,
                                const char * buf, size_t len)
{
  return len;
}
static int dummy_read_label (struct iio_dev * d, struct iio_chan_spec const * c, char * label)
{
  return 0;
}

static unsigned long draw_mask (hegel_testcase * tc)
{
  unsigned long m = 0;
  int n = hegel_draw_int (tc, 0, 3);
  for (int i = 0; i < n; i++) {
    int b = hegel_draw_int (tc, 0, 20) ? hegel_draw_int (tc, 0, 3) : hegel_draw_int (tc, 0, 40);
    m |= 1UL << b;
  }
  return m;
}

static void test_attrs (hegel_testcase * tc)
{
  static const char * ext_names[] = { "powerdown", "sync", "mode" };
  static const int types[] = { IIO_VOLTAGE, IIO_CURRENT, IIO_TEMP };
  struct fake_dev * f = fake_new (1);
  struct iio_dev * indio_dev = &f->op.indio_dev;
  struct iio_chan_spec * chans = hegel_alloc (tc, sizeof (*chans) * MAXCH);
  struct iio_chan_spec_ext_info * ext = hegel_alloc (tc, sizeof (*ext) * MAXCH * 4);
  struct model * m = hegel_alloc (tc, sizeof *m);
  int nch = hegel_draw_int (tc, 1, MAXCH);
  int has_label = hegel_draw_int (tc, 0, 3) == 0;
  struct iio_dev_attr * p;
  int seen = 0;

  if (has_label) f->info.read_label = dummy_read_label;
  for (int c = 0; c < nch; c++) {
    struct iio_chan_spec * ch = &chans[c];
    hegel_start_span (tc, hegel_label ("iio.chan"));
    ch->type = types[hegel_draw_int (tc, 0, 2)];
    ch->output = hegel_draw_bool (tc);
    ch->indexed = hegel_draw_bool (tc);
    ch->channel = hegel_draw_int (tc, -1, 2);
    ch->differential = hegel_draw_int (tc, 0, 4) == 0;
    ch->modified = hegel_draw_int (tc, 0, 3) == 0;
    ch->channel2 = ch->modified && !ch->differential ? hegel_draw_int (tc, IIO_MOD_X, IIO_MOD_Y)
                                                     : hegel_draw_int (tc, 0, 2);
    if (hegel_draw_int (tc, 0, 4) == 0) ch->extend_name = "supply";
    ch->info_mask_separate = draw_mask (tc);
    ch->info_mask_separate_available = draw_mask (tc);
    ch->info_mask_shared_by_type = draw_mask (tc);
    ch->info_mask_shared_by_type_available = draw_mask (tc);
    ch->info_mask_shared_by_dir = draw_mask (tc);
    ch->info_mask_shared_by_dir_available = hegel_draw_bool (tc) ? draw_mask (tc) : 0;
    ch->info_mask_shared_by_all = draw_mask (tc);
    ch->info_mask_shared_by_all_available = hegel_draw_bool (tc) ? draw_mask (tc) : 0;
    if (c > 0 && hegel_draw_int (tc, 0, 3) == 0) ch->parent = &chans[0];
    if (hegel_draw_bool (tc)) {
      struct iio_chan_spec_ext_info * e = &ext[c * 4];
      int ne = hegel_draw_int (tc, 1, 3);
      for (int k = 0; k < ne; k++) {
        e[k].name = ext_names[hegel_draw_int (tc, 0, 2)];
        e[k].shared = hegel_draw_int (tc, IIO_SEPARATE, IIO_SHARED_BY_ALL);
        if (hegel_draw_bool (tc)) e[k].read = dummy_ext_read;
        if (hegel_draw_bool (tc)) e[k].write = dummy_ext_write;
      }
      e[ne].name = NULL;
      ch->ext_info = e;
    }
    hegel_stop_span (tc, 0);
  }
  indio_dev->channels = chans;
  indio_dev->num_channels = nch;

  for (int c = 0; c < nch; c++) {
    int want = model_channel (m, &chans[c], has_label);
    int got = iio_device_add_channel_sysfs (indio_dev, &chans[c]);
    char note[96];
    snprintf (note, sizeof note, "channel %d: kernel %d model %d", c, got, want);
    hegel_note (tc, note);
    HEGEL_ASSERT (got == want, "channel %d: iio_device_add_channel_sysfs returned %d, model %d",
                  c, got, want);
    if (got < 0) break;
  }

  list_for_each_entry (p, &f->op.channel_attr_list, l) {
    int found = -1;
    for (int i = 0; i < m->n; i++)
      if (strcmp (m->a[i].name, p->dev_attr.attr.name) == 0) found = i;
    HEGEL_ASSERT (found >= 0, "unexpected attribute \"%s\"", p->dev_attr.attr.name);
    HEGEL_ASSERT (p->dev_attr.attr.mode == m->a[found].mode, "\"%s\" mode %o want %o",
                  p->dev_attr.attr.name, p->dev_attr.attr.mode, m->a[found].mode);
    HEGEL_ASSERT (p->c != NULL, "\"%s\" has no channel", p->dev_attr.attr.name);
    seen++;
  }
  HEGEL_ASSERT (seen == m->n, "%d attributes created, model %d", seen, m->n);
  iio_free_chan_devattr_list (&f->op.channel_attr_list);
  free (f);
}

int main (void)
{
  hegel_run_test_n (test_attrs, 1500);
  return 0;
}
