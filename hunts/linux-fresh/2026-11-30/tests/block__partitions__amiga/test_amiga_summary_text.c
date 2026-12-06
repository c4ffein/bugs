/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    block/partitions/amiga.c  amiga_partition() (the "Be even more
**            informative" block, lines 174-194)
** Property:  what the probe appends to state->pp_buf is text: no NUL byte
**            before pp_buf.len, so strlen (seq_buf_str (&pp_buf)) equals
**            pp_buf.len and the summary line reaches its final "\n" when the
**            caller prints it.
** Contract:  the only consumer, block/partitions/core.c:155 (and 170),
**            prints the buffer with printk (KERN_INFO "%s", seq_buf_str
**            (&state->pp_buf)): a C string.  struct seq_buf's len counts what
**            was written (include/linux/seq_buf.h); bytes after an embedded
**            NUL are written, counted, and never printed: the rest of this
**            partition's description, every later partition, and the newline
**            that ends the log line.
** Inputs:    a well-formed RDB with 0..3 valid PartitionBlocks of small
**            geometry; each partition's DosType (DosEnvVec longword 16) is
**            any 4 bytes.  On-disk, untrusted; AmigaOS's own types carry a
**            small binary last byte ("DOS\0" .. "DOS\7"), which is why
**            amiga.c prints byte 3 as ^@ .. ^_ when it is below ' '.
** Would catch: an on-disk byte copied into the summary with %c without a
**            look at its value.
** Artifact risk: none from the shims: glibc's vsnprintf and the kernel's
**            both emit the byte 0 for "%c" with 0 and count it.  Only a NUL
**            is asserted against, not other unprintable bytes, which printk
**            passes on (and escapes on the way out).
** Expected:  red? on v7.4-rc2, by reading: lines 180-190 special-case
**            dostype[3] only; dostype[0..2] go through "%c" as they are, so
**            a DosType whose first, second or third byte is 0 puts a NUL in
**            the buffer.  Cosmetic (a truncated log line); low confidence
**            that it is worth a patch. */
#include "common.h"

static
void
test_summary_text (
hegel_testcase *            tc)
{
  struct hunt_layout  L;
  struct hunt_expect  E;
  struct parsed_partitions * state;
  const char *        text;
  size_t              len;
  int                 res;
  int                 m;
  int                 i;
  int                 j;

  hunt_gen_layout (tc, &L, 3, HUNT_GEN_ONLY_VALID);
  for (i = 0; i < L.n; i ++) {                    /* any 4 bytes, the low ones (0 included) on purpose */
    for (j = 0; j < 4; j ++)
      L.node[i].dostype[j] = (unsigned char) (hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, 0x20)
                                                                   : hegel_draw_int (tc, 0, 0xFF));
  }
  hunt_write_layout (&L);
  hunt_expect_layout (&L, &E);
  hunt_note_layout (tc, &L);

  state = hunt_state_new ();
  res   = amiga_partition (state);
  m     = hunt_check_always (state, res);
  hunt_check_parts (state, &L, &E, m);

  len  = state->pp_buf.len;
  text = seq_buf_str (&state->pp_buf);
  HEGEL_ASSERT (strlen (text) == len,
                "the probe wrote %zu bytes of summary for %d partition(s), but the string "
                "the caller prints stops after %zu (\"%s\"): a NUL byte from the disk went "
                "into pp_buf", len, m, strlen (text), text);
  HEGEL_ASSERT ((len > 0) && (text[len - 1] == '\n'),
                "summary of a recognised RDB does not end with a newline: \"%s\"", text);

  hunt_state_free (state);
}

int
main (void)
{
  hegel_run_test_n (test_summary_text, 1000);
  return (0);
}
