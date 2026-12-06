/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Bookkeeping of the miXart mailbox (mixart_core.c) over a sequence of
** blocking sends, non-blocking sends, board answers, timeouts and late
** answers.
**
** mgr->msg_processed counts the non-blocking messages whose answer has not
** been handled yet: snd_mixart_send_msg_nonblock increments it, and the irq
** thread decrements it when it processes an answer that nobody waits for
** (snd_mixart_process_msg).  mixart_sync_nonblock_events (mixart.c) waits
** for it to reach 0 before prepare / hw_free.  Properties:
**   P1  a non-blocking send that fails (no free frame: -EBUSY) leaves
**       msg_processed unchanged — nothing was sent, no answer will come;
**   P2  msg_processed always equals (successful non-blocking sends) -
**       (their answers handled), whatever else happens: in particular a
**       late answer to a blocking send that timed out is not counted as a
**       non-blocking answer;
**   P3  every frame the board answers in is eventually given back to it on
**       the outbound free FIFO (else the board loses a frame for good);
**   P4  every blocking send the board answers returns 0, and after it no
**       answer is pending.
** The board model is core_sim.h. */
#include "hegel_c.h"
#include "core_sim.h"

static void answer_queued (int * nb_answered, int * nb_queued)
{
  u32 one = 0;
  sim_policy_answer (0x13000a, &one, 1);
  sim_device_step ();
  *nb_answered += *nb_queued;
  *nb_queued = 0;
}

static void test_accounting (hegel_testcase * tc)
{
  int slot[4];
  sim_draw_slots (tc, slot);
  sim_setup (slot, 6);

  int nb_ok = 0, nb_answered = 0, nb_queued = 0;
  u32 timed_out[32];
  int ntimed_out = 0;
  int step = 0;

  hegel_collection c = hegel_collection_new (tc, 1, 20);
  while (hegel_collection_more (tc, c)) {
    int op = hegel_draw_int (tc, 0, 4);
    char note[120];
    sim_collect_returned ();
    if (fifo_count (MSG_INBOUND_FREE_HEAD, MSG_INBOUND_FREE_TAIL) == 0 && hegel_draw_bool (tc))
      sim_give_free_frames (2);

    switch (op) {
    case 0: {                                   /* non-blocking send */
      snprintf (note, sizeof note, "step %d: nonblock send (%u free frames)", step,
                fifo_count (MSG_INBOUND_FREE_HEAD, MSG_INBOUND_FREE_TAIL));
      hegel_note (tc, note);
      int before = atomic_read (&sim.mgr->msg_processed);
      u32 w = 7;
      struct mixart_msg m = { .message_id = MSG_STREAM_STOP_INPUT_STAGE_PACKET,
                              .uid = { 0, 0 }, .data = &w, .size = 4 };
      int err = snd_mixart_send_msg_nonblock (sim.mgr, &m);
      if (err == 0) {
        nb_ok++;
        nb_queued++;
      } else {
        HEGEL_ASSERT (atomic_read (&sim.mgr->msg_processed) == before,
                      "P1: failed nonblock send (err %d) moved msg_processed %d -> %d", err,
                      before, atomic_read (&sim.mgr->msg_processed));
      }
      break;
    }
    case 1:                                     /* the board answers the queued ones */
      snprintf (note, sizeof note, "step %d: board answers %d queued messages", step, nb_queued);
      hegel_note (tc, note);
      answer_queued (&nb_answered, &nb_queued);
      break;
    case 2:                                     /* blocking send, answered */
    case 3: {                                   /* blocking send, the board stays silent */
      if (nb_queued) answer_queued (&nb_answered, &nb_queued);
      if (fifo_count (MSG_INBOUND_FREE_HEAD, MSG_INBOUND_FREE_TAIL) == 0) sim_give_free_frames (1);
      if (fifo_count (MSG_INBOUND_FREE_HEAD, MSG_INBOUND_FREE_TAIL) == 0) break;
      u32 frame = dev_rd (dev_rd (MSG_INBOUND_FREE_TAIL));
      snprintf (note, sizeof note, "step %d: blocking send in frame %#x, board %s", step, frame,
                op == 2 ? "answers" : "silent");
      hegel_note (tc, note);
      u32 status = 0;
      if (op == 2) {
        u32 zero = 0;
        sim_policy_answer (MSG_SYSTEM_SEND_SYNCHRO_CMD, &zero, 1);
      } else {
        memset (&sim.policy, 0, sizeof sim.policy);
        sim.policy.mode = SIM_SILENT;
      }
      struct mixart_msg m = { .message_id = MSG_SYSTEM_SEND_SYNCHRO_CMD, .uid = { 0, 0 },
                              .data = NULL, .size = 0 };
      int err = snd_mixart_send_msg (sim.mgr, &m, sizeof status, &status);
      if (op == 2) {
        HEGEL_ASSERT (err == 0, "P4: answered blocking send returned %d", err);
        HEGEL_ASSERT (sim.mgr->pending_event == 0, "P4: pending_event %#x after the answer",
                      sim.mgr->pending_event);
      } else {
        HEGEL_ASSERT (err == -EIO, "silent board: blocking send returned %d, not -EIO", err);
        if (ntimed_out < 32) timed_out[ntimed_out++] = frame;
      }
      break;
    }
    case 4: {                                   /* a late answer to a timed-out send */
      if (ntimed_out == 0) break;
      if (nb_queued) answer_queued (&nb_answered, &nb_queued);
      int i = hegel_draw_int (tc, 0, ntimed_out - 1);
      u32 f = timed_out[i];
      timed_out[i] = timed_out[--ntimed_out];
      snprintf (note, sizeof note, "step %d: late answer in frame %#x (pending_event %#x)", step,
                f, sim.mgr->pending_event);
      hegel_note (tc, note);
      int nret = sim.nreturned;
      u8 payload[4] = { 0, 0, 0, 0 };
      sim_late_answer (f, MSG_SYSTEM_SEND_SYNCHRO_CMD, payload, 4);
      sim_collect_returned ();
      int back = 0;
      for (int j = nret; j < sim.nreturned; j++) back |= sim.returned[j] == f;
      HEGEL_ASSERT (back, "P3: frame %#x answered late was never given back to the board", f);
      break;
    }
    }
    HEGEL_ASSERT (atomic_read (&sim.mgr->msg_processed) == nb_ok - nb_answered,
                  "P2: msg_processed %d, but %d nonblock sends minus %d answers = %d",
                  atomic_read (&sim.mgr->msg_processed), nb_ok, nb_answered, nb_ok - nb_answered);
    HEGEL_ASSERT (sim_fifos_ok (), "a FIFO pointer left its stack");
    step++;
  }
  hegel_collection_free (tc, c);
}

int main (void)
{
  hegel_run_test_n (test_accounting, 1000);
  return 0;
}
