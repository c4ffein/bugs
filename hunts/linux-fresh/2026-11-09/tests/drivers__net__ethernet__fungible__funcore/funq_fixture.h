/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* funq_fixture.h — a fake Fungible device for tests that #include
** drivers/net/ethernet/fungible/funcore/fun_queue.c.
**
** - struct fun_dev with a doorbell window (plain memory, db_stride 1).
** - fun_submit_admin_sync_cmd (fun_dev.c, not compiled here): records the
**   request bytes and answers like the device would for EPSQ/EPCQ create:
**   a fun_admin_generic_create_rsp whose id is fx_next_id, or fails with
**   fx_admin_rc.
** - fx_callback: a cq_callback_t that appends what it receives to a log
**   (the 64-bit stamp at message offset 8, the message length if known,
**   and a copy of the first bytes). */

#ifndef FUNQ_FIXTURE_H
#define FUNQ_FIXTURE_H

#define FX_NDB 256

static u8 fx_last_req[256];
static size_t fx_last_req_len;
static int fx_admin_calls;
static int fx_admin_rc;
static u32 fx_next_id;

int
fun_submit_admin_sync_cmd (struct fun_dev *fdev, struct fun_admin_req_common *cmd,
                           void *rsp, size_t rspsize, unsigned int timeout)
{
  (void)fdev; (void)timeout;
  fx_admin_calls++;
  fx_last_req_len = (size_t)cmd->len8 * 8;
  if (fx_last_req_len > sizeof fx_last_req)
    fx_last_req_len = sizeof fx_last_req;
  memcpy (fx_last_req, cmd, fx_last_req_len);    /* rsp may overlay cmd */
  if (fx_admin_rc)
    return fx_admin_rc;
  struct fun_admin_generic_create_rsp r;
  memset (&r, 0, sizeof r);
  r.common.op = cmd->op;
  r.id = cpu_to_be32 (fx_next_id);
  memcpy (rsp, &r, rspsize < sizeof r ? rspsize : sizeof r);
  return 0;
}

struct fx_dev {
  struct fun_dev fdev;
  struct device dev;
  u32 dbs[FX_NDB];
};

static struct fx_dev *
fx_dev_new (hegel_testcase *tc, unsigned q_depth)
{
  struct fx_dev *fx = hegel_alloc (tc, sizeof *fx);
  fx->dev.numa_node = 0;
  fx->fdev.dev = &fx->dev;
  fx->fdev.dbs = fx->dbs;
  fx->fdev.db_stride = 1;
  fx->fdev.q_depth = q_depth;
  fx_admin_calls = 0;
  fx_admin_rc = 0;
  fx_next_id = 0;
  kshim_fail_alloc_after = -1;
  return fx;
}

/* ---- callback log ----
** Every message is at least 16 bytes; its stamp is the u64 at offset 8.
** A test that knows more about the message sets fx_verify, which runs
** inside the callback (gathered messages are freed right after it). */
#define FX_LOG_MAX 512
static u64 fx_log[FX_LOG_MAX];
static unsigned fx_nlog;
static void (*fx_verify) (const void *msg, u64 stamp);

static void
fx_callback (struct fun_queue *funq, void *data, void *msg, const struct fun_cqe_info *info)
{
  (void)funq; (void)data; (void)info;
  u64 stamp;
  memcpy (&stamp, (const u8 *)msg + 8, sizeof stamp);
  if (fx_verify)
    fx_verify (msg, stamp);
  if (fx_nlog < FX_LOG_MAX)
    fx_log[fx_nlog++] = stamp;
}

#endif /* FUNQ_FIXTURE_H */
