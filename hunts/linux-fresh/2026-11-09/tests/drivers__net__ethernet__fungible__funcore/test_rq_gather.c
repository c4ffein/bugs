/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* fun_queue.c: responses delivered through the receive queue
** (FUN_REQ_COMMON_FLAG_CQE_IN_RQBUF): fun_data_from_rq, fun_rq_update_pos
** and fun_process_cq's RQ reposting, against a device model.
**
** Device model, as the driver's accounting implies: the device fills RQ
** buffers in order; a response of at most one page goes at the current
** offset of the current buffer if it fits there (offsets strictly
** increasing), else at offset 0 of the next buffer, and is described by one
** SGL (nsgl = 1, dataop rqbuf bufoff); a longer response starts a new buffer
** and continues at offset 0 of the following ones (nsgl > 1).  The device
** may only use buffers the driver made available (the initial rq_depth - 1
** plus every buffer reposted through the RQ doorbell).
**
** Properties:
**  1. rq_model — every response reaches the callback once, in order, with
**     exactly the bytes the device wrote (single-buffer responses in place,
**     multi-buffer ones gathered); after each fun_process_cq the driver's
**     current buffer is the device's, the number of buffers reposted equals
**     the number the device finished with, rq_tail advanced by that number
**     mod rq_depth and was written to the RQ doorbell; nothing leaks.
**  2. rq_robust — a CQE flagged CQE_IN_RQBUF with arbitrary suboff8 /
**     nsgl / total_len / bufoff (a confused or hostile device) must not make
**     the driver read outside the CQ ring or hand the callback a message
**     that runs past its RQ page.  Device-trust robustness; see the wiki. */

#include "hegel_c.h"
#include "kshim.h"
#include "fun_queue.c"
#include "funq_fixture.h"

#define MAXMSG 128
static u32 msg_len[MAXMSG + 1];          /* by stamp */
static int verify_bad;
static char verify_why[160];

static u8
pattern (u64 stamp, u32 i)
{
  return (u8)(stamp * 131 + i * 7 + (i >> 8));
}

static void
verify_msg (const void *msg, u64 stamp)
{
  if (stamp == 0 || stamp > MAXMSG) {
    verify_bad = 1;
    snprintf (verify_why, sizeof verify_why, "callback got unknown stamp %llu",
              (unsigned long long)stamp);
    return;
  }
  const u8 *m = msg;
  for (u32 i = 16; i < msg_len[stamp]; i++)
    if (m[i] != pattern (stamp, i)) {
      verify_bad = 1;
      snprintf (verify_why, sizeof verify_why,
                "message %llu (%u bytes): byte %u is %02x, device wrote %02x",
                (unsigned long long)stamp, msg_len[stamp], i, m[i], pattern (stamp, i));
      return;
    }
}

static struct fun_queue *
make_rq_queue (hegel_testcase *tc, struct fx_dev *fx, u32 rq_depth, u32 cq_depth)
{
  struct fun_queue_alloc_req req;
  memset (&req, 0, sizeof req);
  req.cqe_size_log2 = 6;
  req.sqe_size_log2 = 6;
  req.cq_depth = cq_depth;
  req.sq_depth = 8;
  req.rq_depth = rq_depth;
  struct fun_queue *funq = fun_alloc_queue (&fx->fdev, 0, &req);
  HEGEL_ASSERT (funq != NULL, "fun_alloc_queue failed");
  funq->rq_db = &fx->dbs[2];               /* fun_create_rq would set it */
  fun_set_cq_callback (funq, fx_callback, NULL);
  return funq;
}

static void
post_cqe (struct fun_queue *funq, u32 *tail, u32 *phase, u8 nsgl, u32 len, u32 bufoff)
{
  u8 *cqe = (u8 *)funq->cqes + ((size_t)*tail << funq->cqe_size_log2);
  memset (cqe, 0, 1u << funq->cqe_size_log2);
  struct fun_rsp_common *rsp = (struct fun_rsp_common *)cqe;
  rsp->op = 1;
  rsp->len8 = 3;
  rsp->flags = cpu_to_be16 (FUN_REQ_COMMON_FLAG_CQE_IN_RQBUF);
  rsp->suboff8 = 1;
  struct fun_dataop_hdr *dop = (struct fun_dataop_hdr *)(cqe + 8);
  dop->nsgl = nsgl;
  dop->total_len = cpu_to_be32 (len);
  struct fun_dataop_rqbuf *rb = (struct fun_dataop_rqbuf *)(cqe + 16);
  rb->bufoff = cpu_to_be32 (bufoff);
  struct fun_cqe_info *info = funq_cqe_info (funq, cqe);
  info->sf_p = cpu_to_be16 (*phase);
  if (++*tail == funq->cq_depth) {
    *tail = 0;
    *phase ^= 1;
  }
}

static void
write_bytes (struct fun_queue *funq, u64 seq, u32 off, u64 stamp, u32 from, u32 n)
{
  u8 *page = page_address (funq->rq_info[seq % funq->rq_depth].page);
  for (u32 i = 0; i < n; i++) {
    u32 at = from + i;
    u8 v;
    if (at < 8)
      v = (u8)at;
    else if (at < 16)
      v = (u8)(stamp >> (8 * (at - 8)));
    else
      v = pattern (stamp, at);
    page[off + i] = v;
  }
}

static void
rq_model (hegel_testcase *tc)
{
  struct fx_dev *fx = fx_dev_new (tc, 4096);
  u32 R = (u32)hegel_draw_int (tc, 2, 12);
  u32 CQ = (u32)hegel_draw_int (tc, 4, 32);
  long live0 = kshim_live_allocs;
  struct fun_queue *funq = make_rq_queue (tc, fx, R, CQ);
  HEGEL_ASSERT (funq->rq_tail == R - 1, "initial rq_tail %u", funq->rq_tail);
  fx_nlog = 0;
  fx_verify = verify_msg;
  verify_bad = 0;
  char buf[160];
  snprintf (buf, sizeof buf, "rq_depth=%u cq_depth=%u", R, CQ);
  hegel_note (tc, buf);

  s64 cur = -1;                 /* device's current buffer sequence number */
  u32 cur_off = 0;
  u64 returned = 0;             /* buffers the driver has reposted */
  u32 ctail = 0, cphase = 1;
  u64 stamp = 0, delivered = 0;

  int rounds = hegel_draw_int (tc, 1, 12);
  for (int r = 0; r < rounds && stamp < MAXMSG; r++) {
    int k = hegel_draw_int (tc, 0, (int)CQ - 1);
    int posted = 0;
    for (int i = 0; i < k && stamp < MAXMSG; i++) {
      hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
      bool big = hegel_draw_int (tc, 0, 7) == 0;
      u32 len = big ? (u32)hegel_draw_int (tc, PAGE_SIZE + 1, 3 * PAGE_SIZE)
                    : (u32)hegel_draw_int (tc, 16, PAGE_SIZE);
      hegel_stop_span (tc, 0);
      u32 al = (cur_off + 7) & ~7u;
      s64 first;
      u32 off, nbuf;
      if (!big && cur >= 0 && al + len <= PAGE_SIZE) {
        first = cur; off = al; nbuf = 0;
      } else {
        first = cur + 1; off = 0; nbuf = big ? (u32)((len + PAGE_SIZE - 1) / PAGE_SIZE) : 1;
      }
      s64 last = first + (nbuf ? nbuf - 1 : 0);
      if ((u64)last >= returned + R - 1)
        break;                                 /* no buffer available: stall */
      stamp++;
      msg_len[stamp] = len;
      if (!big) {
        write_bytes (funq, (u64)first, off, stamp, 0, len);
        post_cqe (funq, &ctail, &cphase, 1, len, off);
        cur_off = off + len;
      } else {
        for (u32 f = 0; f < nbuf; f++) {
          u32 n = len - f * PAGE_SIZE < PAGE_SIZE ? len - f * PAGE_SIZE : PAGE_SIZE;
          write_bytes (funq, (u64)first + f, 0, stamp, f * PAGE_SIZE, n);
          cur_off = n;
        }
        post_cqe (funq, &ctail, &cphase, (u8)nbuf, len, 0);
      }
      cur = last;
      posted++;
      snprintf (buf, sizeof buf, "msg %llu: %u bytes, buffer seq %lld..%lld, offset %u",
                (unsigned long long)stamp, len, (long long)first, (long long)last, off);
      hegel_note (tc, buf);
    }

    u16 tail0 = funq->rq_tail;
    unsigned got = fun_process_cq (funq, 0);
    HEGEL_ASSERT (!verify_bad, "%s", verify_why);
    HEGEL_ASSERT (got == (unsigned)posted, "round %d: processed %u of %d", r, got, posted);
    for (unsigned i = 0; i < got; i++)
      HEGEL_ASSERT (fx_log[delivered + i] == delivered + i + 1, "out-of-order delivery");
    delivered += got;
    u32 delta = (funq->rq_tail + R - tail0) % R;
    returned += delta;
    u64 finished = cur < 0 ? 0 : (u64)cur;      /* buffers before the current one */
    HEGEL_ASSERT (returned == finished,
                  "round %d: driver reposted %llu buffers, device finished %llu", r,
                  (unsigned long long)returned, (unsigned long long)finished);
    if (cur >= 0)
      HEGEL_ASSERT (funq->rq_buf_idx == (u64)cur % R, "driver at buffer %u, device at %llu",
                    funq->rq_buf_idx, (unsigned long long)((u64)cur % R));
    HEGEL_ASSERT (fx->dbs[2] == funq->rq_tail || delta == 0, "RQ doorbell %u, rq_tail %u",
                  fx->dbs[2], funq->rq_tail);
  }
  fx_verify = NULL;
  fun_free_queue (funq);
  HEGEL_ASSERT (kshim_live_allocs == live0, "%ld allocations leaked",
                kshim_live_allocs - live0);
}

/* ---- robustness ---- */
static struct fun_queue *rb_q;
static int rb_bad;
static char rb_why[160];
static u32 rb_len;
static u8 rb_nsgl;

static void
rb_callback (struct fun_queue *funq, void *data, void *msg, const struct fun_cqe_info *info)
{
  (void)data; (void)info;
  const u8 *m = msg;
  const u8 *ring = funq->cqes;
  size_t ring_sz = (size_t)funq->cq_depth << funq->cqe_size_log2;
  if (m >= ring && m < ring + ring_sz)
    return;                                     /* the CQE itself (error fallback) */
  for (u32 i = 0; i < funq->rq_depth; i++) {
    const u8 *pg = page_address (funq->rq_info[i].page);
    if (m >= pg && m < pg + PAGE_SIZE) {
      if ((size_t)(m - pg) + rb_len > PAGE_SIZE) {
        rb_bad = 1;
        snprintf (rb_why, sizeof rb_why,
                  "callback got a %u-byte message at offset %zu of a %lu-byte RQ page",
                  rb_len, (size_t)(m - pg), (unsigned long)PAGE_SIZE);
      }
      return;
    }
  }
  /* Not the CQE and not inside any RQ page: fine only for a multi-SGL
  ** response, which the driver gathers into a buffer of its own. */
  if (rb_nsgl == 1) {
    rb_bad = 1;
    snprintf (rb_why, sizeof rb_why,
              "single-SGL response handed to the callback at %p, outside every RQ page",
              msg);
  }
}

static void
rq_robust (hegel_testcase *tc)
{
  struct fx_dev *fx = fx_dev_new (tc, 4096);
  u32 R = (u32)hegel_draw_int (tc, 2, 8);
  struct fun_queue *funq = make_rq_queue (tc, fx, R, (u32)hegel_draw_int (tc, 2, 8));
  fun_set_cq_callback (funq, rb_callback, NULL);
  rb_q = funq;
  rb_bad = 0;
  u32 tail = (u32)hegel_draw_int (tc, 0, (int)funq->cq_depth - 1);
  /* bring the driver's head to `tail` without messages */
  funq->cq_head = (u16)tail;

  u8 *cqe = (u8 *)funq->cqes + ((size_t)tail << funq->cqe_size_log2);
  u8 suboff8 = (u8)hegel_draw_int (tc, 0, 255);
  u8 nsgl = (u8)hegel_draw_int (tc, 0, 4);
  u32 len = (u32)hegel_draw_int (tc, 0, 4 * PAGE_SIZE);
  u32 bufoff = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  rb_len = len;
  rb_nsgl = nsgl;
  char buf[128];
  snprintf (buf, sizeof buf, "CQE slot %u: suboff8=%u nsgl=%u total_len=%u bufoff=%u", tail,
            suboff8, nsgl, len, bufoff);
  hegel_note (tc, buf);
  struct fun_rsp_common *rsp = (struct fun_rsp_common *)cqe;
  rsp->flags = cpu_to_be16 (FUN_REQ_COMMON_FLAG_CQE_IN_RQBUF);
  rsp->suboff8 = suboff8;
  size_t cqe_sz = 1u << funq->cqe_size_log2;
  size_t ring_sz = (size_t)funq->cq_depth * cqe_sz;
  size_t dop_at = (size_t)tail * cqe_sz + (size_t)suboff8 * 8;
  /* the device's dataop, wherever suboff8 says, when that is inside the ring */
  if (dop_at + 16 <= ring_sz) {
    struct fun_dataop_hdr *dop = (struct fun_dataop_hdr *)((u8 *)funq->cqes + dop_at);
    dop->nsgl = nsgl;
    dop->total_len = cpu_to_be32 (len);
    ((struct fun_dataop_rqbuf *)(dop->imm))->bufoff = cpu_to_be32 (bufoff);
  }
  struct fun_cqe_info *info = funq_cqe_info (funq, cqe);
  info->sf_p = cpu_to_be16 (funq->cq_phase);

  fun_process_cq (funq, 1);
  HEGEL_ASSERT (!rb_bad, "%s", rb_why);
  fun_free_queue (funq);
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (rq_model, 1000);
  rc |= hegel_run_test_result_n (rq_robust, 1000);
  return rc;
}
