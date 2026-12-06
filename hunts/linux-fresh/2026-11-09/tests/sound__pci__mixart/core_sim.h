/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* core_sim.h — sound/pci/mixart/mixart_core.c (the mailbox and the interrupt
** handlers) compiled straight from the kernel tree, plus a model of the
** embedded side of the miXart board ("the device").
**
** BAR0 (16 MiB) and BAR1 (4 KiB) are plain zeroed memory registered with the
** kshim iomem checker.  The device reads and writes them directly (no hooks),
** big-endian like the board.  It owns 32 message frames at the real
** MSG_FRAME_OFFSET + i * MSG_FRAME_SIZE addresses and the four mailbox FIFOs:
**
**   inbound free   device puts free frames, driver takes them   (send_msg)
**   inbound post   driver posts requests, device takes them
**   outbound post  device posts answers / commands / notifies    (irq thread)
**   outbound free  driver gives frames back, device takes them   (get_msg)
**
** While the driver sleeps in schedule_timeout (snd_mixart_send_msg*), the
** device takes every posted request, records it in sim.req[], and answers as
** sim.policy says: it writes the answer into the request frame, posts it on
** the outbound FIFO and runs the hard and threaded interrupt handlers, as the
** kernel would.  schedule_timeout returns nonzero only if the irq thread
** called wake_up, i.e. exactly when the kernel's sleeper would wake.
**
** Include this file once, from the test, after hegel_c.h. */
#ifndef CORE_SIM_H
#define CORE_SIM_H

#include "hegel_c.h"
#include "mixart_core.c"

#define SIM_NFRAMES      32
#define SIM_MAX_REQS     64
#define SIM_MAX_WORDS    (MSG_DEFAULT_SIZE / 4)
#define SIM_STACK_SLOTS  (MSG_BOUND_STACK_SIZE / 4)

struct sim_req {                 /* a request as the device read it */
  u32 frame;
  u32 size, message_id, uid_obj, uid_desc;
  u32 size_header, off_t16, size_t16, off_drv, size_drv, expected;
  u32 nwords;
  u32 words[SIM_MAX_WORDS];
};

enum sim_answer_mode {
  SIM_ANSWER = 0,                /* answer the request in its own frame */
  SIM_SILENT,                    /* take the request, answer nothing (driver times out) */
  SIM_NOTIFY,                    /* recycle the request frame, post a NOTIFY of `notify` */
};

struct sim_policy {
  enum sim_answer_mode mode;
  u32 notify;                    /* SIM_NOTIFY: the notification word posted */
  u32 answer_id;                 /* message id written in the answer */
  u32 size_field;                /* the frame's size field (descriptor + payload) */
  u32 nbytes;                    /* payload bytes written at frame + MSG_HEADER_SIZE */
  u8  payload[1024];             /* payload, already in device (big-endian) byte order */
};

struct sim {
  struct mixart_mgr * mgr;
  unsigned char *     ba0;
  unsigned char *     ba1;
  struct pci_dev      pci;
  struct snd_card     cards[MIXART_MAX_CARDS];
  struct snd_mixart * chips[MIXART_MAX_CARDS];
  /* device-side frame pool */
  u32  pool[SIM_NFRAMES];
  int  npool;
  /* requests seen */
  struct sim_req req[SIM_MAX_REQS];
  int  nreq;
  /* frames the driver gave back on the outbound free FIFO */
  u32  returned[256];
  int  nreturned;
  /* answers posted whose frames the driver has not given back yet */
  u32  outstanding[SIM_NFRAMES];
  int  noutstanding;
  struct sim_policy policy;
  int  irq_runs;
};

static struct sim sim;

/* ---- the device's view of BAR0: big-endian 32-bit words ---- */
static u32 dev_rd (u32 off)
{
  u32 v;
  memcpy (&v, sim.ba0 + off, 4);
  return be32_to_cpu (v);
}
static void dev_wr (u32 off, u32 val)
{
  u32 v = cpu_to_be32 (val);
  memcpy (sim.ba0 + off, &v, 4);
}

static u32 fifo_next (u32 stack, u32 p)
{
  p += 4;
  if (p >= stack + MSG_BOUND_STACK_SIZE) p = stack;
  return p;
}
static void fifo_push (u32 stack, u32 head_reg, u32 val)
{
  u32 h = dev_rd (head_reg);
  dev_wr (h, val);
  dev_wr (head_reg, fifo_next (stack, h));
}
static int fifo_pop (u32 stack, u32 head_reg, u32 tail_reg, u32 * val)
{
  u32 t = dev_rd (tail_reg), h = dev_rd (head_reg);
  if (t == h) return 0;
  *val = dev_rd (t);
  dev_wr (tail_reg, fifo_next (stack, t));
  return 1;
}
static u32 fifo_count (u32 head_reg, u32 tail_reg)
{
  u32 t = dev_rd (tail_reg), h = dev_rd (head_reg);
  return ((h - t) & (MSG_BOUND_STACK_SIZE - 1)) / 4;
}
static int fifo_ptr_ok (u32 stack, u32 reg)
{
  u32 p = dev_rd (reg);
  return p >= stack && p < stack + MSG_BOUND_STACK_SIZE && (p & 3) == 0;
}

static u32 sim_frame_addr (int i) { return MSG_FRAME_OFFSET + (u32) i * MSG_FRAME_SIZE; }

/* Take back the frames the driver returned (outbound free FIFO). */
static void sim_collect_returned (void)
{
  u32 f;
  while (fifo_pop (MSG_OUTBOUND_FREE_STACK, MSG_OUTBOUND_FREE_HEAD, MSG_OUTBOUND_FREE_TAIL, &f)) {
    if (sim.nreturned < (int) ARRAY_SIZE (sim.returned)) sim.returned[sim.nreturned++] = f;
    for (int i = 0; i < sim.noutstanding; i++)
      if (sim.outstanding[i] == f) {
        sim.outstanding[i] = sim.outstanding[--sim.noutstanding];
        break;
      }
    if (sim.npool < SIM_NFRAMES) sim.pool[sim.npool++] = f;
  }
}

static int sim_take_frame (u32 * f)
{
  sim_collect_returned ();
  if (sim.npool == 0) return 0;
  *f = sim.pool[--sim.npool];
  return 1;
}

/* Put `n` pool frames on the inbound free FIFO (the driver's send budget). */
static void sim_give_free_frames (int n)
{
  u32 f;
  for (int i = 0; i < n && sim_take_frame (&f); i++)
    fifo_push (MSG_INBOUND_FREE_STACK, MSG_INBOUND_FREE_HEAD, f);
}

/* Raise the outbound doorbell interrupt and run both handlers, as the kernel
** would (hard handler, then the thread when it asks for it). */
static void sim_raise_irq (void)
{
  u32 omisr;
  memcpy (&omisr, sim.ba1 + MIXART_PCI_OMISR_OFFSET, 4);
  omisr |= MIXART_OIDI;                        /* LE register, LE host */
  memcpy (sim.ba1 + MIXART_PCI_OMISR_OFFSET, &omisr, 4);
  if (snd_mixart_interrupt (0, sim.mgr) == IRQ_WAKE_THREAD) {
    sim.irq_runs++;
    snd_mixart_threaded_irq (0, sim.mgr);
  }
}

/* Write a message into frame f, device side. */
static void sim_write_frame (u32 f, u32 size_field, u32 id, u32 uo, u32 ud,
                             const u8 * payload, u32 nbytes)
{
  dev_wr (f, size_field);
  dev_wr (f + 4, id);
  dev_wr (f + 8, uo);
  dev_wr (f + 12, ud);
  if (nbytes) memcpy (sim.ba0 + f + MSG_HEADER_SIZE, payload, nbytes);
}

/* Post a word on the outbound FIFO (answer, command or notification). */
static void sim_post (u32 word)
{
  fifo_push (MSG_OUTBOUND_POST_STACK, MSG_OUTBOUND_POST_HEAD, word);
}

/* Read one posted request out of its frame. */
static void sim_read_req (u32 f, struct sim_req * r)
{
  r->frame = f;
  r->size = dev_rd (f);
  r->message_id = dev_rd (f + 4);
  r->uid_obj = dev_rd (f + 8);
  r->uid_desc = dev_rd (f + 12);
  r->size_header = dev_rd (f + 16);
  r->off_t16 = dev_rd (f + 20);
  r->size_t16 = dev_rd (f + 24);
  r->off_drv = dev_rd (f + 28);
  r->size_drv = dev_rd (f + 32);
  r->expected = dev_rd (f + 36);
  r->nwords = r->size_t16 / 4;
  if (r->nwords > SIM_MAX_WORDS) r->nwords = SIM_MAX_WORDS;
  for (u32 i = 0; i < r->nwords; i++) r->words[i] = dev_rd (f + MSG_HEADER_SIZE + 4 * i);
}

/* The device handles every request posted so far, as sim.policy says. */
static void sim_device_step (void)
{
  u32 w;
  while (fifo_pop (MSG_INBOUND_POST_STACK, MSG_INBOUND_POST_HEAD, MSG_INBOUND_POST_TAIL, &w)) {
    u32 f = w & ~(u32) MSG_TYPE_MASK;
    struct sim_req tmp, * r = sim.nreq < SIM_MAX_REQS ? &sim.req[sim.nreq++] : &tmp;
    sim_read_req (f, r);
    switch (sim.policy.mode) {
    case SIM_ANSWER:
      sim_write_frame (f, sim.policy.size_field, sim.policy.answer_id, 0, 0,
                       sim.policy.payload, sim.policy.nbytes);
      if (sim.noutstanding < SIM_NFRAMES) sim.outstanding[sim.noutstanding++] = f;
      sim_post (f | MSG_TYPE_ANSWER);
      sim_raise_irq ();
      break;
    case SIM_SILENT:
      if (sim.noutstanding < SIM_NFRAMES) sim.outstanding[sim.noutstanding++] = f;
      break;
    case SIM_NOTIFY:
      if (sim.npool < SIM_NFRAMES) sim.pool[sim.npool++] = f;
      sim_post (sim.policy.notify);
      sim_raise_irq ();
      break;
    }
  }
}

static long sim_schedule (long timeout)
{
  int before = kshim_wakeups;
  sim_device_step ();
  return kshim_wakeups != before ? timeout : 0;
}

/* Answer a request later (after the driver gave up on it): frame f. */
static void sim_late_answer (u32 f, u32 id, const u8 * payload, u32 nbytes)
{
  sim_write_frame (f, MSG_DESCRIPTOR_SIZE + nbytes, id, 0, 0, payload, nbytes);
  sim_post (f | MSG_TYPE_ANSWER);
  sim_raise_irq ();
}

/* A command from the device (timer notify, traces): its own frame. */
static int sim_send_command (u32 id, const u8 * payload, u32 nbytes)
{
  u32 f;
  if (!sim_take_frame (&f)) return 0;
  sim_write_frame (f, MSG_DESCRIPTOR_SIZE + nbytes, id, 0, 0, payload, nbytes);
  if (sim.noutstanding < SIM_NFRAMES) sim.outstanding[sim.noutstanding++] = f;
  sim_post (f | MSG_TYPE_COMMAND);
  sim_raise_irq ();
  return 1;
}

/* Encode host-order words as the device stores them (big-endian). */
static void sim_words_to_payload (const u32 * w, u32 n, u8 * out)
{
  for (u32 i = 0; i < n; i++) {
    u32 v = cpu_to_be32 (w[i]);
    memcpy (out + 4 * i, &v, 4);
  }
}

static void sim_policy_answer (u32 id, const u32 * words, u32 nwords)
{
  memset (&sim.policy, 0, sizeof sim.policy);
  sim.policy.mode = SIM_ANSWER;
  sim.policy.answer_id = id;
  sim.policy.nbytes = 4 * nwords;
  sim.policy.size_field = MSG_DESCRIPTOR_SIZE + 4 * nwords;
  sim_words_to_payload (words, nwords, sim.policy.payload);
}

/* Fresh board, manager and four chips.  `slot[i]` is where each FIFO's
** pointers start (0..SIM_STACK_SLOTS-1), so tests reach the wrap-around;
** `nfree` frames go on the inbound free FIFO (the rest stay in the pool). */
static void sim_setup (const int slot[4], int nfree)
{
  memset (&sim, 0, sizeof sim);
  kshim_n_iomem = 0;
  kshim_iomem_oob = 0;
  kshim_iomem_fatal = 1;
  kshim_warn_count = 0;
  kshim_warn_fatal = 1;
  kshim_wakeups = 0;
  kshim_period_elapsed = 0;
  kshim_read_hook = NULL;
  kshim_write_hook = NULL;
  kshim_schedule_hook = sim_schedule;

  sim.ba0 = calloc (1, MIXART_BA0_SIZE);
  sim.ba1 = calloc (1, MIXART_BA1_SIZE);
  sim.mgr = calloc (1, sizeof *sim.mgr);
  if (!sim.ba0 || !sim.ba1 || !sim.mgr) hegel_health_fail ("out of memory for the board model");
  kshim_iomem_add (sim.ba0, MIXART_BA0_SIZE);
  kshim_iomem_add (sim.ba1, MIXART_BA1_SIZE);

  struct mixart_mgr * mgr = sim.mgr;
  mgr->pci = &sim.pci;
  mgr->irq = 5;
  mgr->mem[0].virt = sim.ba0;
  mgr->mem[1].virt = sim.ba1;
  mutex_init (&mgr->lock);
  mutex_init (&mgr->msg_lock);
  mutex_init (&mgr->setup_mutex);
  mutex_init (&mgr->mixer_mutex);
  atomic_set (&mgr->msg_processed, 0);
  mgr->num_cards = MIXART_MAX_CARDS;
  for (int i = 0; i < MIXART_MAX_CARDS; i++) {
    sim.chips[i] = calloc (1, sizeof *sim.chips[i]);
    if (!sim.chips[i]) hegel_health_fail ("out of memory for a chip");
    sim.chips[i]->mgr = mgr;
    sim.chips[i]->chip_idx = i;
    sim.chips[i]->card = &sim.cards[i];
    mgr->chip[i] = sim.chips[i];
  }

  static const u32 stacks[4] = { MSG_INBOUND_FREE_STACK, MSG_INBOUND_POST_STACK,
                                 MSG_OUTBOUND_POST_STACK, MSG_OUTBOUND_FREE_STACK };
  static const u32 heads[4]  = { MSG_INBOUND_FREE_HEAD, MSG_INBOUND_POST_HEAD,
                                 MSG_OUTBOUND_POST_HEAD, MSG_OUTBOUND_FREE_HEAD };
  static const u32 tails[4]  = { MSG_INBOUND_FREE_TAIL, MSG_INBOUND_POST_TAIL,
                                 MSG_OUTBOUND_POST_TAIL, MSG_OUTBOUND_FREE_TAIL };
  for (int i = 0; i < 4; i++) {
    u32 p = stacks[i] + 4 * (u32) slot[i];
    dev_wr (heads[i], p);
    dev_wr (tails[i], p);
  }

  for (int i = SIM_NFRAMES - 1; i >= 0; i--) sim.pool[sim.npool++] = sim_frame_addr (i);
  sim_give_free_frames (nfree);
  snd_mixart_init_mailbox (mgr);
}

/* Draw the FIFO start slots: mostly right before the wrap point. */
static void sim_draw_slots (hegel_testcase * tc, int slot[4])
{
  for (int i = 0; i < 4; i++) {
    if (hegel_draw_bool (tc)) slot[i] = SIM_STACK_SLOTS - 1 - hegel_draw_int (tc, 0, 6);
    else                      slot[i] = hegel_draw_int (tc, 0, SIM_STACK_SLOTS - 1);
  }
}

static int sim_fifos_ok (void)
{
  return fifo_ptr_ok (MSG_INBOUND_FREE_STACK, MSG_INBOUND_FREE_HEAD)
      && fifo_ptr_ok (MSG_INBOUND_FREE_STACK, MSG_INBOUND_FREE_TAIL)
      && fifo_ptr_ok (MSG_INBOUND_POST_STACK, MSG_INBOUND_POST_HEAD)
      && fifo_ptr_ok (MSG_INBOUND_POST_STACK, MSG_INBOUND_POST_TAIL)
      && fifo_ptr_ok (MSG_OUTBOUND_POST_STACK, MSG_OUTBOUND_POST_HEAD)
      && fifo_ptr_ok (MSG_OUTBOUND_POST_STACK, MSG_OUTBOUND_POST_TAIL)
      && fifo_ptr_ok (MSG_OUTBOUND_FREE_STACK, MSG_OUTBOUND_FREE_HEAD)
      && fifo_ptr_ok (MSG_OUTBOUND_FREE_STACK, MSG_OUTBOUND_FREE_TAIL);
}

/* A running PCM stream for the timer-notify tests. */
struct sim_stream {
  struct snd_pcm_substream subs;
  struct snd_pcm_runtime   rt;
};

static struct mixart_stream * sim_stream_slot (int card, int pcm, int capture, int sub)
{
  struct snd_mixart * chip = sim.chips[card];
  return capture ? &chip->capture_stream[pcm] : &chip->playback_stream[pcm][sub];
}

static u32 sim_buffer_id (int card, int pcm, int capture, int sub)
{
  return ((u32) card << MIXART_NOTIFY_CARD_OFFSET) | ((u32) pcm << MIXART_NOTIFY_PCM_OFFSET)
       | (capture ? MIXART_NOTIFY_CAPT_MASK : 0) | (u32) sub;
}

/* Send a MSG_SERVICES_TIMER_NOTIFY command with n entries. */
static int sim_timer_notify (u32 n, const u32 * ids, const u64 * pos)
{
  u32 w[1 + 4 * 40];
  u32 nw = 1;
  w[0] = n;
  for (u32 i = 0; i < n && i < 40; i++) {
    w[nw++] = ids[i];
    w[nw++] = 1;                                  /* validity */
    w[nw++] = (u32) (pos[i] >> 32);
    w[nw++] = (u32) pos[i];
  }
  if (nw > SIM_MAX_WORDS) nw = SIM_MAX_WORDS;     /* a frame payload is at most 512 bytes */
  u8 payload[MSG_DEFAULT_SIZE];
  sim_words_to_payload (w, nw, payload);
  return sim_send_command (MSG_SERVICES_TIMER_NOTIFY, payload, 4 * nw);
}

#endif /* CORE_SIM_H */
