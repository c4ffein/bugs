/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* at73c213 mixer: for every control, any value its info callback declares
** valid (count values in [min, max]) reads back unchanged through get, put
** returns 0 or 1 (never an error with a working SPI bus), and putting the
** same value again reports "no change" (0).  Sequences of puts on random
** controls, from the reset, post-init or an arbitrary register image. */
#include "at73_harness.h"

static void test_roundtrip (hegel_testcase *tc)
{
  struct snd_kcontrol k[AT73_NCTL];
  struct snd_at73c213 *chip;
  int nops, op;

  at73_world_reset ();
  chip = at73_mixer_chip (tc, k, -1);
  at73_note_image (tc, "initial image", chip->reg_image);

  nops = hegel_draw_int (tc, 1, 20);
  for (op = 0; op < nops; op++) {
    int i = hegel_draw_int (tc, 0, AT73_NCTL - 1);
    const struct snd_kcontrol_new *n = &snd_at73c213_controls[i];
    struct snd_ctl_elem_info info;
    struct snd_ctl_elem_value v, g;
    unsigned int c;
    int r;
    char buf[200];

    memset (&info, 0, sizeof info);
    memset (&v, 0, sizeof v);
    memset (&g, 0, sizeof g);
    r = n->info (&k[i], &info);
    HEGEL_ASSERT (r == 0, "%s: info returned %d", n->name, r);
    HEGEL_ASSERT (info.count >= 1 && info.count <= 2, "%s: info count %u", n->name, info.count);
    HEGEL_ASSERT (info.value.integer.min <= info.value.integer.max,
                  "%s: info range [%ld, %ld] empty", n->name,
                  info.value.integer.min, info.value.integer.max);

    for (c = 0; c < info.count; c++)
      v.value.integer.value[c] = (long) hegel_draw_i64 (tc, info.value.integer.min,
                                                        info.value.integer.max);
    snprintf (buf, sizeof buf, "op %d: put '%s' (range [%ld, %ld]) = {%ld, %ld}", op, n->name,
              info.value.integer.min, info.value.integer.max,
              v.value.integer.value[0], v.value.integer.value[1]);
    hegel_note (tc, buf);

    r = n->put (&k[i], &v);
    HEGEL_ASSERT (r == 0 || r == 1, "%s: put returned %d", n->name, r);

    n->get (&k[i], &g);
    for (c = 0; c < info.count; c++)
      HEGEL_ASSERT (g.value.integer.value[c] == v.value.integer.value[c],
                    "%s: value[%u] put %ld, get returned %ld", n->name, c,
                    v.value.integer.value[c], g.value.integer.value[c]);

    r = n->put (&k[i], &v);
    HEGEL_ASSERT (r == 0, "%s: putting the value just read back reports a change (%d)",
                  n->name, r);
  }
  HEGEL_ASSERT (at73w.spi_bad_reg == 0 && at73w.spi_bad_len == 0,
                "malformed SPI writes: bad reg %d, bad len %d",
                at73w.spi_bad_reg, at73w.spi_bad_len);
}

int main (void)
{
  hegel_run_test_n (test_roundtrip, 1000);
  return 0;
}
