/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl-debugfs.c (CONFIG_VISL_DEBUGFS): one debugfs blob per traced OUTPUT
** buffer, "bitstream<sequence>", cleared on STREAMOFF unless
** keep_bitstream_buffers.  Model-checked over a drawn sequence of traced
** frames (payload 1..length bytes of drawn data, sequence numbers that may
** repeat, as they do after a STREAMOFF/STREAMON with
** keep_bitstream_buffers) and clears:
**  - visl_debugfs_init returns 0 and creates the "visl" and "bitstream"
**    directories;
**  - after a trace, the blob list holds one blob per distinct name traced
**    since the last clear, in order, each a copy of the first payload bytes
**    of plane 0 with blob.size == payload, each with a live dentry; a
**    repeated name keeps the first blob (debugfs refuses the duplicate) and
**    leaks nothing (live dentry count unchanged);
**  - after a clear the list is empty and only the two directories remain;
**  - deinit removes everything.
** The debugfs shim models name collisions (-EEXIST) and counts dentries.
** Expected green. */
#define CONFIG_VISL_DEBUGFS 1
#include "visl-debugfs.c"
#include "visl_globals.h"

#define MAX_FRAMES 12

struct model_blob { char name[32]; u8 * data; size_t size; };

static void check_list (struct visl_dev * dev, struct model_blob * m, int n)
{
  struct visl_blob * b;
  int i = 0;
  list_for_each_entry (b, &dev->bitstream_blobs, list) {
    HEGEL_ASSERT (i < n, "more blobs than traced names (%d)", n);
    HEGEL_ASSERT (b->dentry && !IS_ERR (b->dentry) && strcmp (b->dentry->name, m[i].name) == 0,
                  "blob %d named '%s', want '%s'", i, b->dentry ? b->dentry->name : "?",
                  m[i].name);
    HEGEL_ASSERT (b->dentry->parent == dev->bitstream_debugfs, "blob %d not in bitstream/", i);
    HEGEL_ASSERT (b->blob.size == m[i].size && memcmp (b->blob.data, m[i].data, m[i].size) == 0,
                  "blob %d holds %lu bytes, want %zu (or different data)", i, b->blob.size,
                  m[i].size);
    i++;
  }
  HEGEL_ASSERT (i == n, "%d blobs, want %d", i, n);
  HEGEL_ASSERT (kshim_debugfs_live == 2 + n, "%d live dentries, want %d", kshim_debugfs_live,
                2 + n);
}

static void test_bitstream (hegel_testcase * tc)
{
  struct visl_dev * dev;
  struct visl_ctx * ctx;
  struct visl_run run;
  struct model_blob m[MAX_FRAMES];
  int n = 0, steps, s, i;

  vh_reset_shim ();
  dev = hegel_alloc (tc, sizeof (*dev));
  ctx = hegel_alloc (tc, sizeof (*ctx));
  ctx->dev = dev;
  HEGEL_ASSERT (visl_debugfs_init (dev) == 0, "visl_debugfs_init failed");
  HEGEL_ASSERT (dev->debugfs_root && !IS_ERR (dev->debugfs_root)
                && strcmp (dev->debugfs_root->name, "visl") == 0
                && dev->bitstream_debugfs && !IS_ERR (dev->bitstream_debugfs)
                && dev->bitstream_debugfs->parent == dev->debugfs_root,
                "directories not created");
  HEGEL_ASSERT (kshim_debugfs_live == 2, "%d dentries after init", kshim_debugfs_live);

  steps = hegel_draw_int (tc, 1, MAX_FRAMES);
  for (s = 0; s < steps; s++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (HEGEL_DRAW_INT (0, 4) == 0) {
      visl_debugfs_clear_bitstream (dev);
      n = 0;
      hegel_stop_span (tc, 0);
      check_list (dev, m, n);
      continue;
    } else {
      struct v4l2_m2m_buffer * mb = hegel_alloc (tc, sizeof (*mb));
      struct vb2_v4l2_buffer * src = &mb->vb;
      unsigned length = hegel_draw_int (tc, 1, 512);
      unsigned payload = hegel_draw_int (tc, 1, length);
      u8 * data = hegel_alloc (tc, length);
      char name[32];
      int dup = 0;

      hegel_draw_bytes (tc, length, length, data, length);
      src->vb2_buf.num_planes = 1;
      src->vb2_buf.planes[0].length = length;
      src->vb2_buf.planes[0].bytesused = payload;
      src->vb2_buf.kshim_vaddr[0] = data;
      src->sequence = hegel_draw_int (tc, 0, 5);
      memset (&run, 0, sizeof run);
      run.src = src;
      hegel_stop_span (tc, 0);

      visl_trace_bitstream (ctx, &run);

      snprintf (name, sizeof name, "bitstream%d", (int) src->sequence);
      for (i = 0; i < n; i++)
        dup |= strcmp (m[i].name, name) == 0;
      if (!dup) {
        snprintf (m[n].name, sizeof m[n].name, "%s", name);
        m[n].data = data;
        m[n].size = payload;
        n++;
      }
      check_list (dev, m, n);
    }
  }
  visl_debugfs_deinit (dev);
  HEGEL_ASSERT (kshim_debugfs_live == 0, "%d dentries after deinit", kshim_debugfs_live);
  HEGEL_ASSERT (dev->debugfs_root == NULL && dev->bitstream_debugfs == NULL,
                "dentry pointers not cleared");
}

int main (void)
{
  hegel_run_test_n (test_bitstream, 1000);
  return 0;
}
