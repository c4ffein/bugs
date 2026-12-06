/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* at73c213 mixer: a put, with ANY long value (the ALSA core does not range
** check unless CONFIG_SND_CTL_INPUT_VALIDATION), changes only the bits of
** the control's own field (mask << shift, decoded from private_value), in
** only its own register(s); every field fits its 8-bit register; and the
** return value is 1 exactly when the register image changed, else 0.
** Controls share registers (volume and switch in LMPG/RMPG, LLOG/RLOG;
** three switches in DAC_CTRL; gain and two switches in PA_CTRL), so a
** field that spills over clobbers a neighbour. */
#include "at73_harness.h"

static long draw_any_value (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  return (long) hegel_draw_i64 (tc, -2, 64);
  case 1:  return (long) hegel_draw_i64 (tc, -70000, 70000);
  default: return (long) hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
  }
}

static void test_isolation (hegel_testcase *tc)
{
  struct snd_kcontrol k[AT73_NCTL];
  struct snd_at73c213 *chip;
  int nops, op, i;

  at73_world_reset ();
  chip = at73_mixer_chip (tc, k, -1);
  at73_note_image (tc, "initial image", chip->reg_image);

  for (i = 0; i < AT73_NCTL; i++) {
    struct at73_field f;
    int j;
    at73_field_of (&snd_at73c213_controls[i], &f);
    for (j = 0; j < f.nregs; j++) {
      HEGEL_ASSERT (f.reg[j] >= 0 && f.reg[j] < AT73_NREGS, "%s: register %#x out of image",
                    snd_at73c213_controls[i].name, f.reg[j]);
      HEGEL_ASSERT (f.bits[j] != 0 && f.bits[j] <= 0xff, "%s: field %#x does not fit a byte",
                    snd_at73c213_controls[i].name, f.bits[j]);
    }
  }

  nops = hegel_draw_int (tc, 1, 20);
  for (op = 0; op < nops; op++) {
    int ci = hegel_draw_int (tc, 0, AT73_NCTL - 1);
    const struct snd_kcontrol_new *n = &snd_at73c213_controls[ci];
    struct at73_field f;
    struct snd_ctl_elem_value v;
    u8 before[AT73_NREGS];
    unsigned int allowed[AT73_NREGS];
    int r, changed = 0, j;
    char buf[200];

    at73_field_of (n, &f);
    memset (&v, 0, sizeof v);
    v.value.integer.value[0] = draw_any_value (tc);
    v.value.integer.value[1] = draw_any_value (tc);
    snprintf (buf, sizeof buf, "op %d: put '%s' = {%ld, %ld}", op, n->name,
              v.value.integer.value[0], v.value.integer.value[1]);
    hegel_note (tc, buf);

    memcpy (before, chip->reg_image, AT73_NREGS);
    memset (allowed, 0, sizeof allowed);
    for (j = 0; j < f.nregs; j++)
      allowed[f.reg[j]] |= f.bits[j];

    r = n->put (&k[ci], &v);
    HEGEL_ASSERT (r == 0 || r == 1, "%s: put returned %d", n->name, r);

    for (j = 0; j < AT73_NREGS; j++) {
      unsigned int diff = (unsigned int) (before[j] ^ chip->reg_image[j]);
      if (diff)
        changed = 1;
      HEGEL_ASSERT ((diff & ~allowed[j]) == 0,
                    "%s: put changed reg %#x bits %#x outside its field %#x (%#x -> %#x)",
                    n->name, j, diff & ~allowed[j], allowed[j], before[j], chip->reg_image[j]);
    }
    HEGEL_ASSERT (r == changed, "%s: put returned %d but the image %s", n->name, r,
                  changed ? "changed" : "did not change");
  }
}

int main (void)
{
  hegel_run_test_n (test_isolation, 1000);
  return 0;
}
