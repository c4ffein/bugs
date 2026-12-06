/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* snd_at73c213_mixer error path: when creating or adding the k-th control
** fails (k drawn), the function returns the error and leaves the card with
** none of its controls (its cleanup removes numids 1..N); on success all
** of them are on the card with distinct numids.  Freeing the card
** afterwards leaves no control alive.  Also: a NULL chip, or a chip
** without a pcm, is -EINVAL and touches nothing. */
#include "at73_harness.h"

static void test_mixer_cleanup (hegel_testcase *tc)
{
  struct snd_card *card = NULL;
  struct snd_at73c213 *chip;
  int r, fail_at;
  char buf[160];

  at73_world_reset ();
  r = snd_card_new (NULL, -1, "at73c213_0", THIS_MODULE, sizeof (struct snd_at73c213), &card);
  HEGEL_ASSERT (r == 0 && card, "fake snd_card_new failed");
  chip = card->private_data;
  chip->card = card;

  if (hegel_draw_int (tc, 0, 9) == 0) {
    /* no pcm yet: the function must refuse */
    r = snd_at73c213_mixer (chip);
    HEGEL_ASSERT (r == -EINVAL, "mixer without a pcm returned %d", r);
    HEGEL_ASSERT (card->n_controls == 0, "mixer without a pcm added %d controls", card->n_controls);
    r = snd_at73c213_mixer (NULL);
    HEGEL_ASSERT (r == -EINVAL, "mixer(NULL) returned %d", r);
    snd_card_free (card);
    return;
  }

  r = snd_pcm_new (card, card->shortname, 0, 1, 0, &chip->pcm);
  HEGEL_ASSERT (r == 0 && chip->pcm, "fake snd_pcm_new failed");
  strscpy (chip->pcm->name, "at73c213");

  /* 2 failable calls per control (new1, add) */
  fail_at = hegel_draw_int (tc, 0, 2 * AT73_NCTL + 2);
  at73w.ops = 0;
  at73w.fail_at = fail_at;
  r = snd_at73c213_mixer (chip);
  snprintf (buf, sizeof buf, "fail_at %d: failed %s (op %d), mixer returned %d, %d controls left",
            fail_at, at73w.failed_what ? at73w.failed_what : "nothing", at73w.failed_op, r,
            card->n_controls);
  hegel_note (tc, buf);
  at73w.fail_at = 0;

  if (at73w.failed_op == 0) {
    struct snd_kcontrol *a, *b;
    HEGEL_ASSERT (r == 0, "mixer failed (%d) with nothing failing", r);
    HEGEL_ASSERT (card->n_controls == AT73_NCTL, "%d controls on the card, expected %d",
                  card->n_controls, AT73_NCTL);
    for (a = card->at73_controls; a; a = a->at73_next)
      for (b = a->at73_next; b; b = b->at73_next)
        HEGEL_ASSERT (a->numid != b->numid, "two controls share numid %u", a->numid);
    HEGEL_ASSERT (strcmp (card->mixername, "at73c213") == 0, "mixername '%s'", card->mixername);
  } else {
    HEGEL_ASSERT (r < 0, "mixer returned %d although %s failed", r, at73w.failed_what);
    HEGEL_ASSERT (card->n_controls == 0, "%d controls left on the card after a failed setup",
                  card->n_controls);
    HEGEL_ASSERT (at73w.ctl_bad_remove == 0, "removed a control not on the card");
  }
  snd_card_free (card);
  HEGEL_ASSERT (at73w.ctl_live == 0, "%d controls leaked", at73w.ctl_live);
  HEGEL_ASSERT (at73w.cards_live == 0 && at73w.pcms_live == 0, "card/pcm leaked");
}

int main (void)
{
  hegel_run_test_n (test_mixer_cleanup, 500);
  return 0;
}
