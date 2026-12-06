/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* fun_queue.c: completion-queue processing (fun_process_cq /
** __fun_process_cq) on a queue built by fun_alloc_queue, against a device
** model that posts CQEs with a phase tag.
**
** Property (cq_model): over random rounds of "the device posts k CQEs
** (never more than depth - 1 outstanding)" and "the driver processes with
** budget m (0 = depth - 1)":
**  - fun_process_cq returns min(outstanding, budget) and hands exactly
**    those CQEs to the callback, in posting order, each once;
**  - cq_head is the number consumed mod depth and cq_phase flips at each
**    wrap; the CQ doorbell gets cq_head | FUN_DB_IRQ_ARM_F;
**  - stray bits in sf_p besides the phase bit do not matter;
**  - fun_free_queue releases every allocation (none left live). */

#include "hegel_c.h"
#include "kshim.h"
#include "fun_queue.c"
#include "funq_fixture.h"

static void
cq_model (hegel_testcase *tc)
{
  struct fx_dev *fx = fx_dev_new (tc, 4096);
  struct fun_queue_alloc_req req;
  memset (&req, 0, sizeof req);
  req.cqe_size_log2 = (u8)hegel_draw_int (tc, 5, 7);        /* 32..128-byte CQEs */
  req.sqe_size_log2 = 6;
  req.cq_depth = (u32)hegel_draw_int (tc, 2, 64);
  req.sq_depth = (u32)hegel_draw_int (tc, 2, 64);
  bool wb = hegel_draw_bool (tc);
  req.sq_flags = wb ? FUN_ADMIN_EPSQ_CREATE_FLAG_HEAD_WB_ADDRESS : 0;
  char buf[128];
  snprintf (buf, sizeof buf, "cq_depth=%u cqe=%uB", req.cq_depth, 1u << req.cqe_size_log2);
  hegel_note (tc, buf);

  long live0 = kshim_live_allocs;
  struct fun_queue *funq = fun_alloc_queue (&fx->fdev, 0, &req);
  HEGEL_ASSERT (funq != NULL, "fun_alloc_queue failed");
  HEGEL_ASSERT (funq->cq_db == &fx->dbs[1] && funq->sq_db == &fx->dbs[0],
                "admin queue doorbells not at SQ0/CQ0");
  fun_set_cq_callback (funq, fx_callback, NULL);
  fx_nlog = 0;
  fx_verify = NULL;

  u32 depth = req.cq_depth, cqe_sz = 1u << req.cqe_size_log2;
  u32 dtail = 0, dphase = 1, outstanding = 0;
  u64 posted = 0, consumed = 0;

  int rounds = hegel_draw_int (tc, 1, 20);
  for (int r = 0; r < rounds; r++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    u32 k = (u32)hegel_draw_int (tc, 0, (int)(depth - 1 - outstanding));
    unsigned max = (unsigned)hegel_draw_int (tc, 0, (int)depth + 1);
    hegel_stop_span (tc, 0);

    for (u32 i = 0; i < k; i++) {
      u8 *cqe = (u8 *)funq->cqes + (size_t)dtail * cqe_sz;
      memset (cqe, 0, cqe_sz);
      struct fun_rsp_common *rsp = (struct fun_rsp_common *)cqe;
      rsp->op = 1;
      rsp->len8 = (u8)(cqe_sz / 8);
      u64 stamp = posted + 1;
      memcpy (cqe + 8, &stamp, sizeof stamp);
      struct fun_cqe_info *info = (struct fun_cqe_info *)(cqe + cqe_sz - sizeof *info);
      u16 junk = (u16)(hegel_draw_int (tc, 0, 0x7fff) << 1);
      info->sf_p = cpu_to_be16 (junk | dphase);
      posted++;
      outstanding++;
      if (++dtail == depth) {
        dtail = 0;
        dphase ^= 1;
      }
    }

    unsigned nlog0 = fx_nlog;
    unsigned got = fun_process_cq (funq, max);
    unsigned budget = max ? max : depth - 1;
    unsigned want = outstanding < budget ? outstanding : budget;
    snprintf (buf, sizeof buf, "round %d: posted %u, budget %u -> processed %u", r, k, max, got);
    hegel_note (tc, buf);
    HEGEL_ASSERT (got == want, "round %d: processed %u of %u outstanding with budget %u",
                  r, got, outstanding, budget);
    HEGEL_ASSERT (fx_nlog - nlog0 == got, "callback ran %u times for %u CQEs",
                  fx_nlog - nlog0, got);
    for (unsigned i = nlog0; i < fx_nlog; i++)
      HEGEL_ASSERT (fx_log[i] == consumed + 1 + (i - nlog0),
                    "round %d: CQE #%llu delivered where #%llu was due", r,
                    (unsigned long long)fx_log[i],
                    (unsigned long long)(consumed + 1 + (i - nlog0)));
    consumed += got;
    outstanding -= got;
    HEGEL_ASSERT (funq->cq_head == consumed % depth, "cq_head %u, consumed %llu", funq->cq_head,
                  (unsigned long long)consumed);
    HEGEL_ASSERT (funq->cq_phase == (u8)(1 ^ ((consumed / depth) & 1)), "cq_phase %u",
                  funq->cq_phase);
    HEGEL_ASSERT (fx->dbs[1] == (funq->cq_head | FUN_DB_IRQ_ARM_F), "CQ doorbell %08x",
                  fx->dbs[1]);
  }

  fun_free_queue (funq);
  HEGEL_ASSERT (kshim_live_allocs == live0, "%ld allocations leaked",
                kshim_live_allocs - live0);
}

int
main (void)
{
  return hegel_run_test_result_n (cq_model, 1000);
}
