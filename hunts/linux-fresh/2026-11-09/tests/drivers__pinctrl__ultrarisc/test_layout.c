/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Register layout after a real probe, for any two registered pins a, b:
**   - ur_get_pin_port(a) is a port whose [pin_base, pin_base + npins)
**     contains a, and its offset in the port is < UR_MAX_PINS_PER_PORT
**     (so ur_set_pin_mux's WARN_ON can't be reached from a valid pin);
**   - writing a's conf nibble through ur_write_pin_conf changes exactly
**     one 4-bit field of one register in the conf window, and that field is
**     different from b's whenever a != b (no two pins alias);
**   - setting a's mux mode through ur_set_pin_mux_by_num changes only a's
**     FUNC_0/FUNC_1 bits, distinct from b's;
**   - pins 53..255 (unregistered) are refused with -EINVAL and touch no
**     register. */
#include "ur_harness.h"

static int diff_bits (const u32 *before, int *reg)
{
  int n = 0;
  for (u32 i = 0; i < UR_MMIO_BYTES / 4; i++)
    if (ur_mmio[i] != before[i]) {
      n += __builtin_popcount (ur_mmio[i] ^ before[i]);
      *reg = (int) i * 4;
    }
  return n;
}

static void test_layout (hegel_testcase *tc)
{
  ur_setup (tc, false);
  unsigned int a = (unsigned int) hegel_draw_int (tc, 0, UR_NPINS - 1);
  unsigned int b = (unsigned int) hegel_draw_int (tc, 0, UR_NPINS - 1);
  char msg[96];
  snprintf (msg, sizeof msg, "pins a=%u b=%u", a, b);
  hegel_note (tc, msg);

  const struct ur_port_desc *pa = ur_get_pin_port (ur_pctldev, a);
  HEGEL_ASSERT (pa, "registered pin %u has no port", a);
  HEGEL_ASSERT (a >= pa->pin_base && a < pa->pin_base + pa->npins, "pin %u outside its port %u..%u",
                a, pa->pin_base, pa->pin_base + pa->npins - 1);
  HEGEL_ASSERT (a - pa->pin_base < UR_MAX_PINS_PER_PORT, "pin %u has port offset %u", a,
                a - pa->pin_base);

  /* conf: all-ones nibble for a, then b, on a zero register file */
  u32 before[UR_MMIO_BYTES / 4];
  int ra = -1, rb = -1;
  memcpy (before, ur_mmio, sizeof before);
  HEGEL_ASSERT (ur_write_pin_conf (ur_pctrl, a, 0xf) == 0, "write conf a failed");
  int nb = diff_bits (before, &ra);
  HEGEL_ASSERT (nb == 4, "conf write of pin %u flipped %d bits", a, nb);
  HEGEL_ASSERT ((u32) ra >= UR_CONF_LO && (u32) ra < UR_CONF_HI, "pin %u's conf in reg %#x", a,
                ra);
  u32 conf = 0;
  HEGEL_ASSERT (ur_read_pin_conf (ur_pctrl, a, &conf) == 0 && conf == 0xf,
                "read back conf of pin %u = %#x", a, conf);
  if (a != b) {
    memcpy (before, ur_mmio, sizeof before);
    HEGEL_ASSERT (ur_write_pin_conf (ur_pctrl, b, 0xf) == 0, "write conf b failed");
    nb = diff_bits (before, &rb);
    HEGEL_ASSERT (nb == 4, "conf write of pin %u flipped %d bits (pin %u already set: alias?)",
                  b, nb, a);
    HEGEL_ASSERT (ur_read_pin_conf (ur_pctrl, a, &conf) == 0 && conf == 0xf,
                  "pin %u's conf changed to %#x by a write to pin %u", a, conf, b);
  }

  /* mux: FUNC_1 then FUNC_0 for a (only the modes its port supports) */
  memset (ur_mmio, 0, sizeof ur_mmio);
  u32 mode = (pa->supported_modes & UR_FUNC_1) ? UR_FUNC_1 : UR_FUNC_0;
  memcpy (before, ur_mmio, sizeof before);
  HEGEL_ASSERT (ur_set_pin_mux_by_num (ur_pctrl, a, mode) == 0, "mux a failed");
  nb = diff_bits (before, &ra);
  HEGEL_ASSERT (nb == 1 && (u32) ra == pa->func_offset,
                "mux of pin %u flipped %d bits, last in reg %#x (port func %#x)", a, nb, ra,
                pa->func_offset);
  if (a != b) {
    const struct ur_port_desc *pb = ur_get_pin_port (ur_pctldev, b);
    u32 mb = (pb->supported_modes & mode) ? mode : UR_FUNC_0;
    memcpy (before, ur_mmio, sizeof before);
    HEGEL_ASSERT (ur_set_pin_mux_by_num (ur_pctrl, b, mb) == 0, "mux b failed");
    nb = diff_bits (before, &rb);
    HEGEL_ASSERT (nb == 1, "mux of pin %u (after pin %u) flipped %d bits", b, a, nb);
  }
  HEGEL_ASSERT (ur_set_pin_mux_by_num (ur_pctrl, a, UR_FUNC_DEFAULT) == 0, "mux default failed");

  /* unsupported mode on a port that lacks it */
  if (!(pa->supported_modes & UR_FUNC_1)) {
    memcpy (before, ur_mmio, sizeof before);
    HEGEL_ASSERT (ur_set_pin_mux_by_num (ur_pctrl, a, UR_FUNC_1) == -EINVAL,
                  "FUNC_1 accepted on pin %u whose port lacks it", a);
    HEGEL_ASSERT (memcmp (before, ur_mmio, sizeof before) == 0, "refused mux wrote a register");
  }

  /* unregistered pins */
  unsigned int bad = (unsigned int) hegel_draw_int (tc, UR_NPINS, 255);
  memcpy (before, ur_mmio, sizeof before);
  HEGEL_ASSERT (ur_write_pin_conf (ur_pctrl, bad, 5) == -EINVAL, "conf write to pin %u", bad);
  HEGEL_ASSERT (ur_read_pin_conf (ur_pctrl, bad, &conf) == -EINVAL, "conf read of pin %u", bad);
  HEGEL_ASSERT (ur_set_pin_mux_by_num (ur_pctrl, bad, UR_FUNC_0) == -EINVAL, "mux of pin %u", bad);
  HEGEL_ASSERT (memcmp (before, ur_mmio, sizeof before) == 0, "refused op on pin %u wrote", bad);
}

int main (void)
{
  hegel_run_test_n (test_layout, 1000);
  return 0;
}
