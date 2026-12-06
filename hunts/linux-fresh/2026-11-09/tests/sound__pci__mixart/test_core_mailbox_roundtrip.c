/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* snd_mixart_send_msg (mixart_core.c: send_msg + get_msg) against a
** well-behaved board, over a sequence of messages that starts the FIFO
** pointers right before their wrap point.
**
** Properties, for every message:
**   - it returns 0;
**   - the frame the device reads holds exactly the descriptor send_msg
**     documents (size = payload + 0x24, id, uid, SizeHeader 0x24, offsets
**     0x24, SizeDLL_T16 = payload, SizeDLL_DRV 0, expected answer size =
**     0x24 + max_resp_size) and the payload words in order;
**   - the posted word is frame | MSG_TYPE_REQUEST, and the inbound-free slot
**     the driver took the frame from is zeroed;
**   - the answer lands in resp_data word for word (host order), nothing is
**     written past the answer's size, and the frame is given back on the
**     outbound free FIFO;
**   - every FIFO pointer stays inside its stack, word aligned. */
#include "hegel_c.h"
#include "core_sim.h"

static void test_roundtrip (hegel_testcase * tc)
{
  int slot[4];
  sim_draw_slots (tc, slot);
  sim_setup (slot, SIM_NFRAMES);

  int n = 0;
  hegel_collection c = hegel_collection_new (tc, 1, 24);
  while (hegel_collection_more (tc, c)) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    u32 id = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
    u32 uo = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
    u32 ud = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
    int nreq = hegel_draw_int (tc, 0, 32);
    u32 req[32];
    for (int i = 0; i < nreq; i++) req[i] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
    int max_resp = 4 * hegel_draw_int (tc, 0, SIM_MAX_WORDS);
    int nresp = hegel_draw_int (tc, 0, max_resp / 4);
    u32 resp_words[SIM_MAX_WORDS];
    for (int i = 0; i < nresp; i++) resp_words[i] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
    hegel_stop_span (tc, 0);

    char note[160];
    snprintf (note, sizeof note, "msg %d: id %#x, %d request words, max_resp %d, %d answer words",
              n, id, nreq, max_resp, nresp);
    hegel_note (tc, note);

    /* keep the driver supplied with free frames, like the firmware does */
    sim_collect_returned ();
    if (fifo_count (MSG_INBOUND_FREE_HEAD, MSG_INBOUND_FREE_TAIL) == 0) sim_give_free_frames (4);

    u32 tail_before = dev_rd (MSG_INBOUND_FREE_TAIL);
    u32 frame_expected = dev_rd (tail_before);
    u32 post_head_before = dev_rd (MSG_INBOUND_POST_HEAD);

    sim_policy_answer (id, resp_words, (u32) nresp);
    u8 * resp = malloc ((size_t) max_resp + 64);
    memset (resp, 0xa5, (size_t) max_resp + 64);
    int nreq_before = sim.nreq;
    int nret_before = sim.nreturned;

    struct mixart_msg m = { .message_id = id, .uid = { uo, ud },
                            .data = nreq ? req : NULL, .size = 4 * (size_t) nreq };
    int err = snd_mixart_send_msg (sim.mgr, &m, max_resp, resp);

    HEGEL_ASSERT (err == 0, "msg %d: snd_mixart_send_msg returned %d", n, err);
    HEGEL_ASSERT (sim.nreq == nreq_before + 1, "msg %d: device saw %d requests, not 1",
                  n, sim.nreq - nreq_before);
    struct sim_req * r = &sim.req[sim.nreq - 1];
    HEGEL_ASSERT (r->frame == frame_expected, "msg %d: request in frame %#x, the free FIFO gave %#x",
                  n, r->frame, frame_expected);
    HEGEL_ASSERT (dev_rd (post_head_before) == (frame_expected | MSG_TYPE_REQUEST),
                  "msg %d: posted word %#x, expected frame|REQUEST %#x", n,
                  dev_rd (post_head_before), frame_expected | MSG_TYPE_REQUEST);
    HEGEL_ASSERT (dev_rd (tail_before) == 0, "msg %d: inbound free slot not cleared (%#x)",
                  n, dev_rd (tail_before));
    HEGEL_ASSERT (r->size == 4 * (u32) nreq + MSG_DESCRIPTOR_SIZE, "msg %d: size field %#x", n, r->size);
    HEGEL_ASSERT (r->message_id == id && r->uid_obj == uo && r->uid_desc == ud,
                  "msg %d: header id/uid %#x/%#x/%#x, sent %#x/%#x/%#x", n,
                  r->message_id, r->uid_obj, r->uid_desc, id, uo, ud);
    HEGEL_ASSERT (r->size_header == MSG_DESCRIPTOR_SIZE && r->off_t16 == MSG_DESCRIPTOR_SIZE
                  && r->off_drv == MSG_DESCRIPTOR_SIZE && r->size_drv == 0,
                  "msg %d: descriptor fields %#x %#x %#x %#x", n,
                  r->size_header, r->off_t16, r->off_drv, r->size_drv);
    HEGEL_ASSERT (r->size_t16 == 4 * (u32) nreq, "msg %d: SizeDLL_T16 %#x", n, r->size_t16);
    HEGEL_ASSERT (r->expected == MSG_DESCRIPTOR_SIZE + (u32) max_resp,
                  "msg %d: expected answer size %#x, want %#x", n, r->expected,
                  MSG_DESCRIPTOR_SIZE + (u32) max_resp);
    for (int i = 0; i < nreq; i++)
      HEGEL_ASSERT (r->words[i] == req[i], "msg %d: request word %d is %#x on the card, sent %#x",
                    n, i, r->words[i], req[i]);
    for (int i = 0; i < nresp; i++) {
      u32 got;
      memcpy (&got, resp + 4 * i, 4);
      HEGEL_ASSERT (got == resp_words[i], "msg %d: answer word %d read as %#x, device wrote %#x",
                    n, i, got, resp_words[i]);
    }
    for (int i = 4 * nresp; i < max_resp + 64; i++)
      HEGEL_ASSERT (resp[i] == 0xa5, "msg %d: byte %d written past the %d-byte answer",
                    n, i, 4 * nresp);
    sim_collect_returned ();
    HEGEL_ASSERT (sim.nreturned == nret_before + 1
                  && sim.returned[sim.nreturned - 1] == frame_expected,
                  "msg %d: frame %#x not given back (returned %d frames)", n, frame_expected,
                  sim.nreturned - nret_before);
    HEGEL_ASSERT (sim_fifos_ok (), "msg %d: a FIFO pointer left its stack", n);
    HEGEL_ASSERT (sim.mgr->pending_event == 0, "msg %d: pending_event still %#x", n,
                  sim.mgr->pending_event);
    free (resp);
    n++;
  }
  hegel_collection_free (tc, c);
  HEGEL_ASSERT (atomic_read (&sim.mgr->msg_processed) == 0, "msg_processed is %d after blocking sends",
                atomic_read (&sim.mgr->msg_processed));
}

int main (void)
{
  hegel_run_test_n (test_roundtrip, 600);
  return 0;
}
