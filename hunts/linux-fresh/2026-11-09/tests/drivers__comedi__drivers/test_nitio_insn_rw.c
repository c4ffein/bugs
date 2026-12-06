/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_insn_write / ni_tio_insn_read), model-based over
** a random sequence of reads and writes on channels 0 (count), 1 (load A),
** 2 (load B) and invalid channels:
**   - write ch1/ch2 stores the LAST data word (data[n-1]) in load A / B,
**     both in the soft copy and in the hardware register; read ch1/ch2
**     returns that value in every one of its n data words;
**   - write ch0 loads data[n-1] into the counter through whichever load
**     register the shared status selects (written, then GI_LOAD pulsed),
**     then restores that load register to its soft value; it never
**     changes the soft load A / B values;
**   - read ch0 returns the software-save register (stable fake value);
**   - write to a channel > 2 is -EINVAL; n == 0 writes nothing;
**   - every insn returns n. */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static void test_insn_rw (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int cidx = c->counter_index, chip = c->chip_index;
  unsigned int model_a = 0, model_b = 0, data[4];
  int steps = hegel_draw_int (tc, 1, 12), i;
  char buf[160];

  nf_subdev.private = c;
  for (i = 0; i < steps; i++) {
    struct comedi_insn insn;
    bool write = hegel_draw_bool (tc);
    unsigned int chan = (unsigned int)hegel_draw_int (tc, 0, 4);
    unsigned int n = (unsigned int)hegel_draw_int (tc, write ? 0 : 1, 4);
    unsigned int k, save, next_b, load_reg;
    int ret;

    for (k = 0; k < 4; k++)
      data[k] = (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
    save = data[0] ^ 0x5a5a5a5au;
    next_b = (unsigned int)hegel_draw_bool (tc);
    nf.rd[chip][NITIO_SW_SAVE_REG (cidx)] = save;
    nf.rd[chip][NITIO_SHARED_STATUS_REG (cidx)] = next_b ? GI_NEXT_LOAD_SRC (cidx) : 0;
    snprintf (buf, sizeof buf, "step %d: %s chan %u n %u data[n-1]=0x%08x next_load=%s", i,
              write ? "write" : "read", chan, n, n ? data[n - 1] : 0u, next_b ? "B" : "A");
    hegel_note (tc, buf);

    memset (&insn, 0, sizeof insn);
    insn.insn = write ? INSN_WRITE : INSN_READ;
    insn.n = n;
    insn.chanspec = chan;
    insn.data = data;
    nf.nlog = 0;
    if (write) {
      ret = ni_tio_insn_write (&nf_cdev, &nf_subdev, &insn, data);
      if (n == 0) {
        HEGEL_ASSERT (ret == 0 && nf.nlog == 0, "n == 0 write returned %d, %u writes", ret, nf.nlog);
        continue;
      }
      if (chan > 2) {
        HEGEL_ASSERT (ret == -EINVAL, "write to channel %u returned %d", chan, ret);
        continue;
      }
      HEGEL_ASSERT (ret == (int)n, "write returned %d, expected %u", ret, n);
      if (chan == 1) {
        model_a = data[n - 1];
        HEGEL_ASSERT (nf.hw[chip][NITIO_LOADA_REG (cidx)] == model_a, "load A not written");
      } else if (chan == 2) {
        model_b = data[n - 1];
        HEGEL_ASSERT (nf.hw[chip][NITIO_LOADB_REG (cidx)] == model_b, "load B not written");
      } else {
        unsigned int j, seen_val = 0, seen_load = 0;

        load_reg = next_b ? NITIO_LOADB_REG (cidx) : NITIO_LOADA_REG (cidx);
        for (j = 0; j < nf.nlog; j++) {
          if (nf.log[j].chip != chip)
            continue;
          if (!seen_val && nf.log[j].reg == load_reg && nf.log[j].value == data[n - 1])
            seen_val = j + 1;
          if (seen_val && !seen_load && nf.log[j].reg == NITIO_CMD_REG (cidx) &&
              (nf.log[j].value & GI_LOAD))
            seen_load = j + 1;
        }
        HEGEL_ASSERT (seen_val && seen_load,
                      "count write: value to load register then GI_LOAD not seen in order");
        HEGEL_ASSERT (nf.hw[chip][load_reg] == (next_b ? model_b : model_a),
                      "count write did not restore the load register: hw 0x%08x soft 0x%08x",
                      nf.hw[chip][load_reg], next_b ? model_b : model_a);
        HEGEL_ASSERT ((nf_soft (c, NITIO_CMD_REG (cidx)) & GI_LOAD) == 0,
                      "GI_LOAD kept in the command soft copy");
      }
    } else {
      unsigned int out[4] = { 0xdeadbeef, 0xdeadbeef, 0xdeadbeef, 0xdeadbeef };

      insn.data = out;
      ret = ni_tio_insn_read (&nf_cdev, &nf_subdev, &insn, out);
      HEGEL_ASSERT (ret == (int)n, "read returned %d, expected %u", ret, n);
      for (k = 0; k < n && chan <= 2; k++) {
        unsigned int want = chan == 0 ? save : chan == 1 ? model_a : model_b;

        HEGEL_ASSERT (out[k] == want, "read chan %u word %u = 0x%08x, expected 0x%08x", chan, k,
                      out[k], want);
      }
    }
    HEGEL_ASSERT (nf_soft (c, NITIO_LOADA_REG (cidx)) == model_a, "soft load A drifted");
    HEGEL_ASSERT (nf_soft (c, NITIO_LOADB_REG (cidx)) == model_b, "soft load B drifted");
  }
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_insn_rw, 1000);
  return 0;
}
