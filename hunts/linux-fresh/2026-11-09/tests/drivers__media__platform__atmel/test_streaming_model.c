/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The vb2 callbacks + interrupt handler of
** drivers/media/platform/atmel/atmel-isi.c (queue_setup, buffer_init /
** prepare / queue / cleanup, start_streaming, stop_streaming,
** isi_interrupt) driven by a model of videobuf2-core's call sequence
** (vb2_core_qbuf / streamon / streamoff / dqbuf), with frame-done
** interrupts injected at random.
**
** The vb2 model follows videobuf2-core.c: STREAMON sets q->streaming
** after calling vb2_start_streaming(), and only if min_queued_buffers (2)
** are queued; otherwise start_streaming is deferred to the QBUF that
** reaches 2, which first hands every queued buffer to buf_queue while
** q->streaming is already 1.
**
** Properties:
**  - vb2_buffer_done is only called on a buffer the driver owns, once per
**    ownership; DONE frames complete in buf_queue order with sequence
**    0, 1, 2, ... per streaming session;
**  - after stop_streaming the driver owns no buffer;
**  - every buffer holding a DMA descriptor holds a distinct one, whose
**    fb_address is the buffer's DMA address; the channel descriptor
**    register points at the active buffer's descriptor;
**  - after buf_cleanup of every buffer, all VIDEO_MAX_FRAME descriptors
**    are back on the free list, once each;
**  - MMIO happens only while the device is runtime-resumed (the
**    pm_runtime_resume_and_get in start_streaming .. pm_runtime_put in
**    stop_streaming).
**
** Suspect: buffer_queue() calls start_dma() when vb2_is_streaming() and no
** buffer is active.  On the deferred path above that is true during
** vb2_start_streaming's buf_queue loop, before start_streaming() has
** resumed the device, reset the ISI and programmed the geometry: DMA and
** ISI_CTRL_EN are written to a possibly clock-gated block.  The MMIO
** assert has its own line. */
#include "isi_harness.h"

#define NBUF_MAX 8
enum bstate { B_DEQ, B_QUEUED, B_DRV, B_DONE };

static struct frame_buffer *bufs[NBUF_MAX];
static enum bstate st[NBUF_MAX];
static int nbuf;
static int drv_fifo[64], fifo_head, fifo_tail;   /* buf_queue order */
static u32 next_seq;

static int buf_index (struct vb2_buffer *vb)
{
  for (int i = 0; i < nbuf; i++)
    if (&bufs[i]->vb.vb2_buf == vb)
      return i;
  return -1;
}

static void on_done (struct vb2_buffer *vb, int state)
{
  int i = buf_index (vb);
  HEGEL_ASSERT (i >= 0, "buffer_done on an unknown buffer");
  HEGEL_ASSERT (st[i] == B_DRV, "buffer_done on buffer %d not owned by the driver (state %d)",
                i, st[i]);
  if (state == VB2_BUF_STATE_DONE) {
    HEGEL_ASSERT (fifo_head < fifo_tail && drv_fifo[fifo_head] == i,
                  "frame completed on buffer %d, oldest queued is %d", i,
                  fifo_head < fifo_tail ? drv_fifo[fifo_head] : -1);
    HEGEL_ASSERT (bufs[i]->vb.sequence == next_seq, "sequence %u, expected %u",
                  bufs[i]->vb.sequence, next_seq);
    next_seq++;
  }
  /* remove i from the fifo wherever it is (ERROR/QUEUED returns) */
  for (int k = fifo_head; k < fifo_tail; k++)
    if (drv_fifo[k] == i) {
      memmove (&drv_fifo[k], &drv_fifo[k + 1], (size_t) (fifo_tail - k - 1) * sizeof (int));
      fifo_tail--;
      break;
    }
  st[i] = state == VB2_BUF_STATE_QUEUED ? B_QUEUED : B_DONE;
}

static void to_driver (struct atmel_isi *isi, int i)
{
  st[i] = B_DRV;
  if (fifo_tail < 64)
    drv_fifo[fifo_tail++] = i;
  isi_video_qops.buf_queue (&bufs[i]->vb.vb2_buf);
}

static bool start_called;

static void vb2_start (struct atmel_isi *isi)
{
  int count = 0;
  for (int i = 0; i < nbuf; i++)
    if (st[i] == B_QUEUED) {
      to_driver (isi, i);
      count++;
    }
  start_called = true;
  next_seq = 0;
  int r = isi_video_qops.start_streaming (&isi->queue, (unsigned int) count);
  HEGEL_ASSERT (r == 0, "start_streaming failed: %d", r);
}

static void check_descriptors (struct atmel_isi *isi)
{
  for (int i = 0; i < nbuf; i++) {
    struct isi_dma_desc *d = bufs[i]->p_dma_desc;
    if (!d)
      continue;
    HEGEL_ASSERT (d->p_fbd->fb_address == (u32) bufs[i]->vb.vb2_buf.dma,
                  "buffer %d descriptor fb_address 0x%x", i, d->p_fbd->fb_address);
    for (int j = 0; j < i; j++)
      HEGEL_ASSERT (bufs[j]->p_dma_desc != d, "buffers %d and %d share a descriptor", j, i);
  }
}

static void test_streaming (hegel_testcase *tc)
{
  h_reset (tc);
  h_draw_sensor (tc, false, 2048);
  int cret;
  struct atmel_isi *isi = h_probe (&cret);
  HEGEL_ASSERT (cret == 0, "notify_complete failed: %d", cret);
  h_done_hook = on_done;
  fifo_head = fifo_tail = 0;
  start_called = false;

  struct vb2_queue *q = &isi->queue;
  unsigned int nb = 0, np = 0, sizes[1];
  struct device *devs[1];
  HEGEL_ASSERT (q->ops->queue_setup (q, &nb, &np, sizes, devs) == 0, "queue_setup");
  HEGEL_ASSERT (np == 1 && sizes[0] == isi->fmt.fmt.pix.sizeimage, "queue_setup sizes");

  nbuf = hegel_draw_int (tc, 2, NBUF_MAX);
  for (int i = 0; i < nbuf; i++) {
    bufs[i] = hegel_alloc (tc, q->buf_struct_size);
    bufs[i]->vb.vb2_buf.vb2_queue = q;
    bufs[i]->vb.vb2_buf.plane_size = sizes[0];
    bufs[i]->vb.vb2_buf.dma = 0x30000000ULL + (u64) i * 0x400000;
    st[i] = B_DEQ;
    HEGEL_ASSERT (q->ops->buf_init (&bufs[i]->vb.vb2_buf) == 0, "buf_init");
  }

  h_pm_strict = 1;
  int steps = hegel_draw_int (tc, 1, 40);
  for (int s = 0; s < steps; s++) {
    int op = hegel_draw_int (tc, 0, 4);
    char note[64];
    snprintf (note, sizeof note, "step %d op %d streaming=%d started=%d", s, op, q->streaming,
              start_called);
    hegel_note (tc, note);
    if (op == 0) {                 /* QBUF */
      int i = hegel_draw_int (tc, 0, nbuf - 1);
      if (st[i] != B_DEQ)
        continue;
      if (q->ops->buf_prepare (&bufs[i]->vb.vb2_buf) != 0)
        continue;
      st[i] = B_QUEUED;
      if (start_called)
        to_driver (isi, i);
      else if (q->streaming) {
        int queued = 0;
        for (int k = 0; k < nbuf; k++)
          queued += st[k] == B_QUEUED;
        if (queued >= (int) q->min_queued_buffers)
          vb2_start (isi);
      }
    } else if (op == 1) {          /* DQBUF */
      for (int i = 0; i < nbuf; i++)
        if (st[i] == B_DONE) {
          st[i] = B_DEQ;
          break;
        }
    } else if (op == 2) {          /* STREAMON */
      if (q->streaming)
        continue;
      int queued = 0;
      for (int k = 0; k < nbuf; k++)
        queued += st[k] == B_QUEUED;
      if (queued >= (int) q->min_queued_buffers)
        vb2_start (isi);
      q->streaming = 1;
    } else if (op == 3) {          /* STREAMOFF */
      if (!q->streaming)
        continue;
      if (start_called)
        q->ops->stop_streaming (q);
      for (int i = 0; i < nbuf; i++)
        HEGEL_ASSERT (st[i] != B_DRV, "buffer %d still owned by the driver after stop", i);
      for (int i = 0; i < nbuf; i++)
        st[i] = B_DEQ;
      fifo_head = fifo_tail = 0;
      q->streaming = 0;
      start_called = false;
    } else {                       /* frame-done interrupt */
      if (!start_called || !isi->active)
        continue;
      h_regs[ISI_STATUS / 4] = isi->enable_preview_path ? ISI_SR_PXFR_DONE : ISI_SR_CXFR_DONE;
      h_regs[ISI_INTMASK / 4] = ISI_SR_CXFR_DONE | ISI_SR_PXFR_DONE;
      isi_interrupt (42, isi);
      h_regs[ISI_STATUS / 4] = 0;
    }
    HEGEL_ASSERT (h_mmio_suspended == 0, "MMIO while runtime-suspended (step %d, op %d)", s, op);
    check_descriptors (isi);
    if (start_called && isi->active) {
      u32 dscr = h_regs[(isi->enable_preview_path ? ISI_DMA_P_DSCR : ISI_DMA_C_DSCR) / 4];
      HEGEL_ASSERT (dscr == (u32) isi->active->p_dma_desc->fbd_phys,
                    "DMA descriptor register 0x%x, active descriptor 0x%x", dscr,
                    (u32) isi->active->p_dma_desc->fbd_phys);
    }
  }

  /* REQBUFS(0): stop if needed, then buf_cleanup every buffer */
  if (q->streaming && start_called)
    q->ops->stop_streaming (q);
  q->streaming = 0;
  h_pm_strict = 0;
  for (int i = 0; i < nbuf; i++)
    q->ops->buf_cleanup (&bufs[i]->vb.vb2_buf);
  HEGEL_ASSERT (h_list_len (&isi->dma_desc_head) == VIDEO_MAX_FRAME,
                "%d descriptors free after cleanup, expected %d",
                h_list_len (&isi->dma_desc_head), VIDEO_MAX_FRAME);
  for (int i = 0; i < VIDEO_MAX_FRAME; i++) {
    int seen = 0;
    for (struct list_head *p = isi->dma_desc_head.next; p != &isi->dma_desc_head; p = p->next)
      seen += p == &isi->dma_desc[i].list;
    HEGEL_ASSERT (seen == 1, "descriptor %d on the free list %d times", i, seen);
  }
}

int main (void)
{
  hegel_run_test_n (test_streaming, 1000);
  return 0;
}
