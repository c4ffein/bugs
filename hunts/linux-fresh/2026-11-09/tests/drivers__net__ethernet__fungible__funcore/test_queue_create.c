/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* fun_queue.c: queue allocation and the admin commands that create queues
** on the device.
**
** Properties:
**  1. alloc_failures — with the n-th allocation failing (any n),
**     fun_alloc_queue returns NULL and leaves nothing allocated; when it
**     succeeds, ids follow the documented scheme (admin q: sq 0 / rq 1 /
**     cq 0; I/O q i with RQ: cq = rq = 2i, sq = 2i + 1; without RQ:
**     sq = cq = i), every RQ entry holds the DMA address of its page,
**     rq_tail = rq_depth - 1, the CQE info sits in the last bytes of a CQE,
**     and fun_free_queue frees everything.
**  2. create_cmds — fun_sq_create / fun_cq_create / fun_create_rq send an
**     EPSQ / EPCQ create whose fields encode their arguments (depth - 1,
**     ring DMA address, entry size, ids, headroom in 2-byte units,
**     interrupt and coalescing settings), the SQ head write-back address is
**     where the driver reads it (funq->sq_head, inside the SQ allocation:
**     the test writes 8 bytes there as the device would), the RQ is created
**     with 8-byte entries and PAGE_SHIFT buffers on its own ring; the
**     returned doorbell is the SQ/CQ doorbell of the id the device assigned,
**     and *qidp is updated only with FUN_ADMIN_RES_CREATE_FLAG_ALLOCATOR; a
**     depth above fdev->q_depth is -EINVAL without any command; an admin
**     failure is passed through without touching *dbp. */

#include "hegel_c.h"
#include "kshim.h"
#include "fun_queue.c"
#include "funq_fixture.h"

static void
draw_req (hegel_testcase *tc, struct fun_queue_alloc_req *req, bool rq)
{
  memset (req, 0, sizeof *req);
  req->cqe_size_log2 = (u8)hegel_draw_int (tc, 5, 7);
  req->sqe_size_log2 = (u8)hegel_draw_int (tc, 4, 7);
  req->cq_depth = (u32)hegel_draw_int (tc, 2, 128);
  req->sq_depth = (u32)hegel_draw_int (tc, 2, 128);
  req->rq_depth = rq ? (u32)hegel_draw_int (tc, 2, 16) : 0;
  req->sq_flags = hegel_draw_bool (tc) ? FUN_ADMIN_EPSQ_CREATE_FLAG_HEAD_WB_ADDRESS : 0;
  req->cq_intcoal_usec = (u8)hegel_draw_int (tc, 0, 255);
  req->cq_intcoal_nentries = (u8)hegel_draw_int (tc, 0, 255);
}

static void
alloc_failures (hegel_testcase *tc)
{
  struct fx_dev *fx = fx_dev_new (tc, 4096);
  struct fun_queue_alloc_req req;
  bool rq = hegel_draw_bool (tc);
  draw_req (tc, &req, rq);
  int qid = hegel_draw_int (tc, 0, 20);
  long n = hegel_draw_int (tc, -1, 24);
  char buf[128];
  snprintf (buf, sizeof buf, "qid=%d rq_depth=%u fail allocation #%ld", qid, req.rq_depth, n);
  hegel_note (tc, buf);

  long live0 = kshim_live_allocs;
  kshim_fail_alloc_after = n;
  struct fun_queue *funq = fun_alloc_queue (&fx->fdev, qid, &req);
  kshim_fail_alloc_after = -1;
  if (!funq) {
    HEGEL_ASSERT (n >= 0, "fun_alloc_queue failed with no allocation failure");
    HEGEL_ASSERT (kshim_live_allocs == live0, "failed fun_alloc_queue leaked %ld allocations",
                  kshim_live_allocs - live0);
    return;
  }
  if (rq) {
    if (qid == 0)
      HEGEL_ASSERT (funq->sqid == 0 && funq->rqid == 1 && funq->cqid == 0, "admin ids");
    else
      HEGEL_ASSERT (funq->cqid == 2u * qid && funq->rqid == funq->cqid
                    && funq->sqid == funq->rqid + 1, "I/O ids %u/%u/%u", funq->sqid,
                    funq->cqid, funq->rqid);
    HEGEL_ASSERT (funq->rq_tail == req.rq_depth - 1, "rq_tail %u", funq->rq_tail);
    for (u32 i = 0; i < req.rq_depth; i++)
      HEGEL_ASSERT (be64_to_cpu (funq->rqes[i].bufaddr)
                    == (u64)(uintptr_t)funq->rq_info[i].page, "RQ entry %u address", i);
    HEGEL_ASSERT (funq->rq_flags & FUN_ADMIN_EPSQ_CREATE_FLAG_RQ, "RQ flag missing");
  } else {
    HEGEL_ASSERT (funq->sqid == (u32)qid && funq->cqid == (u32)qid, "ids without RQ");
  }
  HEGEL_ASSERT (funq->cqe_info_offset + sizeof (struct fun_cqe_info)
                == (1u << req.cqe_size_log2), "CQE info offset %u", funq->cqe_info_offset);
  HEGEL_ASSERT (funq->cq_phase == 1 && funq->cq_head == 0, "initial CQ state");
  if (req.sq_flags & FUN_ADMIN_EPSQ_CREATE_FLAG_HEAD_WB_ADDRESS)
    HEGEL_ASSERT ((const u8 *)funq->sq_head
                  == (const u8 *)funq->sq_cmds + ((size_t)req.sq_depth << req.sqe_size_log2),
                  "SQ head write-back not right after the ring");
  fun_free_queue (funq);
  HEGEL_ASSERT (kshim_live_allocs == live0, "fun_free_queue left %ld allocations",
                kshim_live_allocs - live0);
}

static void
create_cmds (hegel_testcase *tc)
{
  unsigned qd = (unsigned)hegel_draw_int (tc, 2, 256);
  struct fx_dev *fx = fx_dev_new (tc, qd);
  struct fun_queue_alloc_req req;
  draw_req (tc, &req, true);
  int qid = hegel_draw_int (tc, 1, 20);
  struct fun_queue *funq = fun_alloc_queue (&fx->fdev, qid, &req);
  HEGEL_ASSERT (funq != NULL, "fun_alloc_queue failed");

  bool alloc = hegel_draw_bool (tc);
  u16 flags = (alloc ? FUN_ADMIN_RES_CREATE_FLAG_ALLOCATOR : 0) | funq->sq_flags;
  fx_next_id = (u32)hegel_draw_int (tc, 0, FX_NDB / 2 - 1);
  fx_admin_rc = hegel_draw_int (tc, 0, 7) == 0 ? -EIO : 0;
  u32 irq = (u32)hegel_draw_int (tc, 0, 63);
  u16 headroom = (u16)(2 * hegel_draw_int (tc, 0, 255));
  u16 tailroom = (u16)hegel_draw_int (tc, 0, 1024);
  char buf[160];
  snprintf (buf, sizeof buf, "q_depth=%u sq_depth=%u cq_depth=%u rq_depth=%u alloc=%d id=%u rc=%d",
            qd, funq->sq_depth, funq->cq_depth, funq->rq_depth, alloc, fx_next_id, fx_admin_rc);
  hegel_note (tc, buf);

  /* ---- SQ ---- */
  u32 sqid = funq->sqid;
  u32 __iomem *db = (u32 *)0x1;
  fx_admin_calls = 0;
  int rc = fun_sq_create (&fx->fdev, flags, funq->sqid, funq->cqid, funq->sqe_size_log2,
                          funq->sq_depth, funq->sq_dma_addr, 3, 5, irq, 0, 0, 0, &sqid, &db);
  if (funq->sq_depth > qd) {
    HEGEL_ASSERT (rc == -EINVAL && fx_admin_calls == 0, "oversized SQ: rc %d, %d cmds", rc,
                  fx_admin_calls);
  } else {
    struct fun_admin_epsq_req *q = (struct fun_admin_epsq_req *)fx_last_req;
    HEGEL_ASSERT (fx_admin_calls == 1, "%d admin commands for one SQ", fx_admin_calls);
    HEGEL_ASSERT (q->common.op == FUN_ADMIN_OP_EPSQ && q->u.create.subop == FUN_ADMIN_SUBOP_CREATE,
                  "SQ create op");
    HEGEL_ASSERT (fx_last_req_len >= sizeof *q, "SQ create len8 %zu bytes < %zu",
                  fx_last_req_len, sizeof *q);
    HEGEL_ASSERT (be16_to_cpu (q->u.create.nentries) == funq->sq_depth - 1, "SQ nentries");
    HEGEL_ASSERT (be64_to_cpu (q->u.create.address) == funq->sq_dma_addr, "SQ address");
    HEGEL_ASSERT (q->u.create.entry_size_log2 == funq->sqe_size_log2, "SQ entry size");
    HEGEL_ASSERT (be32_to_cpu (q->u.create.id) == funq->sqid
                  && be32_to_cpu (q->u.create.epcqid) == funq->cqid, "SQ ids");
    HEGEL_ASSERT (be16_to_cpu (q->u.create.intid) == irq, "SQ intid");
    HEGEL_ASSERT (q->u.create.intcoal_holdoff_nentries == 3
                  && q->u.create.intcoal_holdoff_usecs == 5, "SQ coalescing");
    if (funq->sq_flags & FUN_ADMIN_EPSQ_CREATE_FLAG_HEAD_WB_ADDRESS) {
      u64 wb = be64_to_cpu (q->u.create.head_wb_address);
      HEGEL_ASSERT (wb == (u64)(uintptr_t)funq->sq_head,
                    "device told to write the SQ head at %llx, driver reads %p",
                    (unsigned long long)wb, (void *)funq->sq_head);
      HEGEL_ASSERT (q->u.create.head_wb_size_log2 == 3, "head wb size");
      u64 head = cpu_to_be64 (funq->sq_depth - 1);
      memcpy ((void *)(uintptr_t)wb, &head, sizeof head);      /* the device's write */
    }
    if (fx_admin_rc) {
      HEGEL_ASSERT (rc == fx_admin_rc && db == (u32 *)0x1 && sqid == funq->sqid,
                    "failed SQ create changed outputs");
    } else {
      HEGEL_ASSERT (rc == 0, "SQ create rc %d", rc);
      HEGEL_ASSERT (db == &fx->dbs[2 * fx_next_id], "SQ doorbell for id %u", fx_next_id);
      HEGEL_ASSERT (sqid == (alloc ? fx_next_id : funq->sqid), "SQ id out %u", sqid);
    }
  }

  /* ---- CQ ---- */
  u32 cqid = funq->cqid;
  db = (u32 *)0x1;
  fx_admin_calls = 0;
  rc = fun_cq_create (&fx->fdev, flags & FUN_ADMIN_RES_CREATE_FLAG_ALLOCATOR, funq->cqid,
                      funq->rqid, funq->cqe_size_log2, funq->cq_depth, funq->cq_dma_addr,
                      headroom, tailroom, 7, 9, irq, 0, 0, &cqid, &db);
  if (funq->cq_depth > qd) {
    HEGEL_ASSERT (rc == -EINVAL && fx_admin_calls == 0, "oversized CQ: rc %d", rc);
  } else {
    struct fun_admin_epcq_req *q = (struct fun_admin_epcq_req *)fx_last_req;
    HEGEL_ASSERT (fx_admin_calls == 1, "%d admin commands for one CQ", fx_admin_calls);
    HEGEL_ASSERT (q->common.op == FUN_ADMIN_OP_EPCQ, "CQ create op");
    HEGEL_ASSERT (fx_last_req_len >= sizeof *q, "CQ create len8");
    HEGEL_ASSERT (be16_to_cpu (q->u.create.nentries) == funq->cq_depth - 1, "CQ nentries");
    HEGEL_ASSERT (be64_to_cpu (q->u.create.address) == funq->cq_dma_addr, "CQ address");
    HEGEL_ASSERT (q->u.create.entry_size_log2 == funq->cqe_size_log2, "CQ entry size");
    HEGEL_ASSERT (be32_to_cpu (q->u.create.id) == funq->cqid
                  && be32_to_cpu (q->u.create.epsqid) == funq->rqid, "CQ ids");
    HEGEL_ASSERT (q->u.create.headroom == headroom / 2, "headroom %u for %u bytes",
                  q->u.create.headroom, headroom);
    HEGEL_ASSERT (be16_to_cpu (q->u.create.tailroom) == tailroom, "tailroom");
    HEGEL_ASSERT (q->u.create.intcoal_holdoff_nentries == 7
                  && q->u.create.intcoal_holdoff_usecs == 9, "CQ coalescing");
    if (fx_admin_rc)
      HEGEL_ASSERT (rc == fx_admin_rc && db == (u32 *)0x1 && cqid == funq->cqid,
                    "failed CQ create changed outputs");
    else
      HEGEL_ASSERT (rc == 0 && db == &fx->dbs[2 * fx_next_id + 1]
                    && cqid == (alloc ? fx_next_id : funq->cqid), "CQ create outputs");
  }

  /* ---- RQ ---- */
  fx_admin_calls = 0;
  u32 rqid0 = funq->rqid;
  rc = fun_create_rq (funq);
  if (funq->rq_depth > qd) {
    HEGEL_ASSERT (rc == -EINVAL && fx_admin_calls == 0, "oversized RQ: rc %d", rc);
  } else {
    struct fun_admin_epsq_req *q = (struct fun_admin_epsq_req *)fx_last_req;
    HEGEL_ASSERT (fx_admin_calls == 1 && q->common.op == FUN_ADMIN_OP_EPSQ, "RQ create op");
    HEGEL_ASSERT (be16_to_cpu (q->u.create.flags) & FUN_ADMIN_EPSQ_CREATE_FLAG_RQ, "RQ flag");
    HEGEL_ASSERT (q->u.create.entry_size_log2 == 3, "RQ entry size log2 %u",
                  q->u.create.entry_size_log2);
    HEGEL_ASSERT (be16_to_cpu (q->u.create.nentries) == funq->rq_depth - 1, "RQ nentries");
    HEGEL_ASSERT (be64_to_cpu (q->u.create.address) == funq->rq_dma_addr, "RQ address");
    HEGEL_ASSERT (q->u.create.buf_size_log2 == PAGE_SHIFT, "RQ buffer size");
    HEGEL_ASSERT (be32_to_cpu (q->u.create.id) == rqid0
                  && be32_to_cpu (q->u.create.epcqid) == funq->cqid, "RQ ids");
    if (!fx_admin_rc)
      HEGEL_ASSERT (rc == 0 && funq->rq_db == &fx->dbs[2 * fx_next_id], "RQ doorbell");
  }
  fun_free_queue (funq);
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (alloc_failures, 1500);
  rc |= hegel_run_test_result_n (create_cmds, 1000);
  return rc;
}
