/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_request_validate (media request .req_validate): a stateless decoder
** request must carry exactly one buffer.  For a drawn request whose object
** list mixes buffer objects (vb2 buffers of visl's OUTPUT queue) and
** non-buffer objects (control handlers), in any order:
**  - no buffer           -> -ENOENT
**  - more than one buffer -> -EINVAL
**  - exactly one          -> vb2_request_validate's result (0 here).
** Expected green. */
#include "visl_video_harness.h"

static void test_request_validate (hegel_testcase * tc)
{
  struct vv_env e;
  struct media_request req;
  int nobj, i, nbuf = 0, ret, want;
  char shape[40];

  vh_reset_shim ();
  memset (&e, 0, sizeof e);
  HEGEL_ASSERT (vv_open (tc, &e) == 0, "default format failed");
  INIT_LIST_HEAD (&req.objects);
  nobj = hegel_draw_int (tc, 0, 8);
  for (i = 0; i < nobj; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (HEGEL_DRAW_BOOL ()) {
      struct vb2_buffer * vb = hegel_alloc (tc, sizeof (struct v4l2_m2m_buffer));
      vb->vb2_queue = &e.m2m->out_q_ctx.q;
      vb->index = i;
      vb->req_obj.is_buffer = 1;
      vb->req_obj.req = &req;
      list_add_tail (&vb->req_obj.list, &req.objects);
      shape[i] = 'B';
      nbuf++;
    } else {
      struct media_request_object * o = hegel_alloc (tc, sizeof (*o));
      o->is_buffer = 0;
      o->req = &req;
      list_add_tail (&o->list, &req.objects);
      shape[i] = 'c';
    }
    hegel_stop_span (tc, 0);
  }
  shape[nobj] = 0;
  hegel_note (tc, shape);

  ret = visl_request_validate (&req);
  want = nbuf == 0 ? -ENOENT : nbuf > 1 ? -EINVAL : 0;
  HEGEL_ASSERT (ret == want, "request '%s': returned %d, want %d", shape, ret, want);
}

int main (void)
{
  hegel_run_test_n (test_request_validate, 500);
  return 0;
}
