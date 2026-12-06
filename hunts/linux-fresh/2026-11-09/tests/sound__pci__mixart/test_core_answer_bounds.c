/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* get_msg (mixart_core.c), reached through snd_mixart_send_msg, when the
** board answers with any size field and any payload length, including sizes
** that are not a multiple of 4 and sizes bigger than the caller's buffer.
**
** Contract read from get_msg: an answer whose size field is below the
** 0x24-byte descriptor, or whose payload is bigger than max_resp_size, is
** refused with -EINVAL and the caller's buffer is not touched; any other
** answer is copied, its whole 32-bit words converted from the board's
** big-endian order, and nothing is written past its payload size.
**
** The caller's buffer is exactly max_resp_size bytes of heap (ASan sees any
** overflow); the frame payload stays inside BAR0 (the kshim iomem checker
** fails the test otherwise). */
#include "hegel_c.h"
#include "core_sim.h"

static void test_answer_bounds (hegel_testcase * tc)
{
  int slot[4];
  sim_draw_slots (tc, slot);
  sim_setup (slot, SIM_NFRAMES);

  int max_resp = hegel_draw_int (tc, 0, MSG_DEFAULT_SIZE);
  if (hegel_draw_bool (tc)) max_resp &= ~3;
  u32 nbytes = (u32) hegel_draw_int (tc, 0, MSG_DEFAULT_SIZE + 64);
  u32 size_field;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  size_field = MSG_DESCRIPTOR_SIZE + nbytes; break;               /* honest */
  case 1:  size_field = (u32) hegel_draw_int (tc, 0, MSG_DESCRIPTOR_SIZE - 1); break;
  default: size_field = MSG_DESCRIPTOR_SIZE + (u32) hegel_draw_int (tc, 0, MSG_DEFAULT_SIZE + 64);
  }
  u8 payload[MSG_DEFAULT_SIZE + 64];
  hegel_draw_bytes (tc, (int) nbytes, (int) nbytes, payload, (int) sizeof payload);

  char note[160];
  snprintf (note, sizeof note, "max_resp %d, size field %#x (payload %d), %u payload bytes written",
            max_resp, size_field, (int) size_field - MSG_DESCRIPTOR_SIZE, nbytes);
  hegel_note (tc, note);

  memset (&sim.policy, 0, sizeof sim.policy);
  sim.policy.mode = SIM_ANSWER;
  sim.policy.answer_id = 0x123;
  sim.policy.size_field = size_field;
  sim.policy.nbytes = nbytes;
  memcpy (sim.policy.payload, payload, nbytes);

  u8 * resp = malloc ((size_t) max_resp + 1);    /* +1: malloc(0) may return NULL */
  u8 * copy = malloc ((size_t) max_resp + 1);
  for (int i = 0; i < max_resp; i++) resp[i] = (u8) (0x5a ^ i);
  memcpy (copy, resp, (size_t) max_resp);

  struct mixart_msg m = { .message_id = 0x123, .uid = { 0, 0 }, .data = NULL, .size = 0 };
  int err = snd_mixart_send_msg (sim.mgr, &m, max_resp, resp);

  int bad = size_field < MSG_DESCRIPTOR_SIZE
         || size_field - MSG_DESCRIPTOR_SIZE > (u32) max_resp;
  if (bad) {
    HEGEL_ASSERT (err == -EINVAL, "malformed answer accepted: err %d", err);
    HEGEL_ASSERT (memcmp (resp, copy, (size_t) max_resp) == 0,
                  "refused answer still wrote the caller's buffer");
  } else {
    u32 len = size_field - MSG_DESCRIPTOR_SIZE;
    HEGEL_ASSERT (err == 0, "answer of %u bytes refused: err %d", len, err);
    /* bytes the device did not write in the frame are whatever the frame
    ** held: the request descriptor area is beyond, so compare only what we
    ** wrote; the frame was zero beyond the request's own words */
    for (u32 w = 0; w < len / 4; w++) {
      u32 dev_word = 0, got;
      if (4 * w + 4 <= nbytes) dev_word = ((u32) payload[4 * w] << 24) | ((u32) payload[4 * w + 1] << 16)
                                       | ((u32) payload[4 * w + 2] << 8) | payload[4 * w + 3];
      else {
        u8 b[4];
        memcpy (b, sim.ba0 + sim.req[0].frame + MSG_HEADER_SIZE + 4 * w, 4);
        dev_word = ((u32) b[0] << 24) | ((u32) b[1] << 16) | ((u32) b[2] << 8) | b[3];
      }
      memcpy (&got, resp + 4 * w, 4);
      HEGEL_ASSERT (got == dev_word, "word %u read as %#x, board holds %#x", w, got, dev_word);
    }
    for (u32 i = len; i < (u32) max_resp; i++)
      HEGEL_ASSERT (resp[i] == copy[i], "byte %u written past the %u-byte answer", i, len);
  }
  HEGEL_ASSERT (sim_fifos_ok (), "a FIFO pointer left its stack");
  free (resp);
  free (copy);
}

int main (void)
{
  hegel_run_test_n (test_answer_bounds, 1000);
  return 0;
}
