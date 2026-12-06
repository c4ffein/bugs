/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (boundary, from trx.h's clear_pci_tx_desc_content): for any
** _size in [0, TX_DESC_SIZE], it zeroes exactly the first
** min(_size, TX_DESC_NEXT_DESC_OFFSET) bytes of the descriptor - so the
** next-descriptor address at offset 40 survives a full clear - and writes
** nothing past that, nor past the descriptor.  Verified against a prefilled
** buffer with guard words.  (The cap at 40 is deliberate; the test encodes
** the documented contract, so this stays green unless the cap logic
** breaks.) */
#include <stdlib.h>
#include "rtl_trx_harness.h"

static void test_clear (hegel_testcase *tc)
{
  tx_buf b;
  int size = hegel_draw_int (tc, 0, TX_DESC_SIZE);
  int clearlen = size > TX_DESC_NEXT_DESC_OFFSET ? TX_DESC_NEXT_DESC_OFFSET : size;
  unsigned char *p;
  int i;
  char note[64];

  tx_buf_init (&b);
  p = (unsigned char *) b.desc;
  for (i = 0; i < TX_DESC_SIZE; i++)
    p[i] = 0xFF;
  snprintf (note, sizeof note, "_size=%d -> clears %d bytes", size, clearlen);
  hegel_note (tc, note);

  clear_pci_tx_desc_content (b.desc, size);

  for (i = 0; i < clearlen; i++)
    HEGEL_ASSERT (p[i] == 0, "byte %d not cleared (_size=%d)", i, size);
  for (i = clearlen; i < TX_DESC_SIZE; i++)
    HEGEL_ASSERT (p[i] == 0xFF, "byte %d cleared but should survive (_size=%d, clearlen=%d)",
                  i, size, clearlen);
  tx_buf_check_guards (tc, &b, "clear_pci_tx_desc_content");
}

int main (void)
{
  rtl_run (test_clear, 500);
  return 0;
}
