/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* queue_setup / buffer_prepare / buffer_cleanup
** (drivers/media/platform/atmel/atmel-isi.c): the vb2 contract
** (include/media/videobuf2-core.h) for size checks and the driver's
** descriptor pool.
**
** Properties:
**  - queue_setup with *num_planes == 0 reports one plane of sizeimage;
**    with *num_planes != 0 it returns -EINVAL iff sizes[0] < sizeimage;
**  - buf_prepare returns -EINVAL iff the plane is smaller than sizeimage,
**    otherwise sets payload = sizeimage and gives the buffer a descriptor
**    with fb_address = its DMA address, next = 0, dma_ctrl = WB;
**  - re-preparing a buffer keeps its descriptor;
**  - with more buffers than descriptors (VIDEO_MAX_FRAME), preparation
**    fails cleanly once the pool is empty, never hands out a descriptor
**    twice, and buf_cleanup gives every descriptor back exactly once. */
#include "isi_harness.h"

#define NB (VIDEO_MAX_FRAME + 4)

static void test_prepare (hegel_testcase *tc)
{
  h_reset (tc);
  h_draw_sensor (tc, false, 2048);
  int cret;
  struct atmel_isi *isi = h_probe (&cret);
  HEGEL_ASSERT (cret == 0, "notify_complete failed: %d", cret);
  struct vb2_queue *q = &isi->queue;
  unsigned long size = isi->fmt.fmt.pix.sizeimage;

  unsigned int nb = 4, np = 0, sizes[1] = { 0 };
  struct device *devs[1];
  HEGEL_ASSERT (q->ops->queue_setup (q, &nb, &np, sizes, devs) == 0 && np == 1
                  && sizes[0] == size, "queue_setup without planes: np=%u size=%u", np,
                sizes[0]);
  np = 1;
  sizes[0] = (unsigned int) hegel_draw_i64 (tc, 0, (int64_t) size * 2 + 1);
  int r = q->ops->queue_setup (q, &nb, &np, sizes, devs);
  HEGEL_ASSERT ((r == -EINVAL) == (sizes[0] < size), "queue_setup(%u) vs sizeimage %lu: %d",
                sizes[0], size, r);

  int n = hegel_draw_int (tc, 1, NB);
  struct frame_buffer **b = hegel_alloc (tc, (size_t) n * sizeof *b);
  int ok = 0;
  for (int i = 0; i < n; i++) {
    b[i] = hegel_alloc (tc, q->buf_struct_size);
    struct vb2_buffer *vb = &b[i]->vb.vb2_buf;
    vb->vb2_queue = q;
    vb->dma = 0x40000000ULL + (u64) i * 0x100000;
    long delta = hegel_draw_int (tc, -2, 2);
    vb->plane_size = (long) size + delta < 0 ? 0 : (unsigned long) ((long) size + delta);
    q->ops->buf_init (vb);
    int pr = q->ops->buf_prepare (vb);
    if (vb->plane_size < size) {
      HEGEL_ASSERT (pr == -EINVAL, "plane %lu < %lu accepted", vb->plane_size, size);
      continue;
    }
    if (ok >= VIDEO_MAX_FRAME) {
      HEGEL_ASSERT (pr == -EINVAL && b[i]->p_dma_desc == NULL,
                    "prepare %d with an empty descriptor pool returned %d", i, pr);
      continue;
    }
    HEGEL_ASSERT (pr == 0, "prepare %d failed: %d", i, pr);
    ok++;
    HEGEL_ASSERT (vb->payload == size, "payload %lu", vb->payload);
    struct isi_dma_desc *d = b[i]->p_dma_desc;
    HEGEL_ASSERT (d != NULL, "no descriptor");
    HEGEL_ASSERT (d->p_fbd->fb_address == (u32) vb->dma && d->p_fbd->next_fbd_address == 0
                    && d->p_fbd->dma_ctrl == ISI_DMA_CTRL_WB, "descriptor contents");
    for (int j = 0; j < i; j++)
      HEGEL_ASSERT (b[j]->p_dma_desc != d, "descriptor shared by %d and %d", j, i);
    HEGEL_ASSERT (q->ops->buf_prepare (vb) == 0 && b[i]->p_dma_desc == d,
                  "re-prepare changed the descriptor");
  }
  HEGEL_ASSERT (h_list_len (&isi->dma_desc_head) == VIDEO_MAX_FRAME - ok,
                "%d free descriptors, expected %d", h_list_len (&isi->dma_desc_head),
                VIDEO_MAX_FRAME - ok);
  for (int i = 0; i < n; i++)
    q->ops->buf_cleanup (&b[i]->vb.vb2_buf);
  HEGEL_ASSERT (h_list_len (&isi->dma_desc_head) == VIDEO_MAX_FRAME,
                "%d free descriptors after cleanup", h_list_len (&isi->dma_desc_head));
}

int main (void)
{
  hegel_run_test_n (test_prepare, 500);
  return 0;
}
