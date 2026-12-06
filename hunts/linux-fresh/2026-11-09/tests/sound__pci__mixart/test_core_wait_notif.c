/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* snd_mixart_send_msg_wait_notif (mixart_core.c): send a request, then wait
** for a notification word instead of an answer.
**
** Contract read from the code and its snd_BUG_ON guards:
**   - a notif_event that is 0, whose two type bits are not MSG_TYPE_NOTIFY,
**     or that has MSG_CANCEL_NOTIFY_MASK set, is refused with -EINVAL before
**     anything is sent (no frame taken from the board);
**   - otherwise the request is posted, and the call returns 0 iff the board
**     posts that very notification (another notification word does not wake
**     it: -EIO after the timeout); afterwards no event is pending when it
**     returned 0. */
#include "hegel_c.h"
#include "core_sim.h"

static void test_wait_notif (hegel_testcase * tc)
{
  int slot[4];
  sim_draw_slots (tc, slot);
  sim_setup (slot, 8);
  kshim_warn_fatal = 0;

  u32 notif;
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:  notif = 0x12345678; break;            /* the value mixart.c uses */
  case 1:  notif = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu); break;
  case 2:  notif = (u32) hegel_draw_u64 (tc, 1, 0x7fffffffu) & ~(u32) MSG_TYPE_MASK; break;
  default: notif = 0; break;
  }
  int valid = notif != 0 && (notif & MSG_TYPE_MASK) == MSG_TYPE_NOTIFY
           && !(notif & MSG_CANCEL_NOTIFY_MASK);

  int same = hegel_draw_int (tc, 0, 3) != 0;
  u32 posted = notif;
  if (!same) {
    posted = (u32) hegel_draw_u64 (tc, 1, 0x7fffffffu) & ~(u32) MSG_TYPE_MASK;
    hegel_assume (tc, posted != notif && posted != 0);
  }
  char note[120];
  snprintf (note, sizeof note, "notif_event %#x (valid %d), board posts %#x", notif, valid, posted);
  hegel_note (tc, note);

  memset (&sim.policy, 0, sizeof sim.policy);
  sim.policy.mode = SIM_NOTIFY;
  sim.policy.notify = posted;

  u32 free_before = fifo_count (MSG_INBOUND_FREE_HEAD, MSG_INBOUND_FREE_TAIL);
  u32 sync = notif;
  struct mixart_msg m = { .message_id = MSG_SYSTEM_WAIT_SYNCHRO_CMD, .uid = { 0, 0 },
                          .data = &sync, .size = sizeof sync };
  int err = snd_mixart_send_msg_wait_notif (sim.mgr, &m, notif);

  if (!valid) {
    HEGEL_ASSERT (err == -EINVAL, "invalid notif_event %#x: returned %d", notif, err);
    HEGEL_ASSERT (sim.nreq == 0, "invalid notif_event, yet %d requests reached the board", sim.nreq);
    HEGEL_ASSERT (fifo_count (MSG_INBOUND_FREE_HEAD, MSG_INBOUND_FREE_TAIL) == free_before,
                  "invalid notif_event, yet a frame was taken");
    return;
  }
  HEGEL_ASSERT (sim.nreq == 1, "%d requests reached the board", sim.nreq);
  HEGEL_ASSERT (sim.req[0].message_id == MSG_SYSTEM_WAIT_SYNCHRO_CMD && sim.req[0].nwords == 1
                && sim.req[0].words[0] == notif,
                "request id %#x words %u [0]=%#x", sim.req[0].message_id, sim.req[0].nwords,
                sim.req[0].words[0]);
  if (same) {
    HEGEL_ASSERT (err == 0, "the awaited notification %#x came, returned %d", notif, err);
    HEGEL_ASSERT (sim.mgr->pending_event == 0, "pending_event %#x after the wake-up",
                  sim.mgr->pending_event);
  } else {
    HEGEL_ASSERT (err == -EIO, "notification %#x is not %#x, returned %d", posted, notif, err);
  }
  HEGEL_ASSERT (kshim_warn_count == 0, "valid call, yet %d WARNs", kshim_warn_count);
  HEGEL_ASSERT (kshim_iomem_oob == 0, "%d accesses outside the BARs", kshim_iomem_oob);
}

int main (void)
{
  hegel_run_test_n (test_wait_notif, 600);
  return 0;
}
