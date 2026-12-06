/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl_trx_harness.h — includes the real rtl8188ee/trx.h (the TX/RX
** descriptor bit-field accessors, the code under test) straight from the
** kernel checkout, over kbits.h.  trx.h is standalone: it includes no
** kernel headers, so only the primitives kbits.h provides plus __packed /
** __LITTLE_ENDIAN are needed.
**
** Include strategy: include-the-.h (trx.h is all `static inline`, so the
** accessors are reachable with no .c and no driver dependencies). */
#ifndef RTL_TRX_HARNESS_H
#define RTL_TRX_HARNESS_H

#include "kbits.h"
#include "hegel_c.h"

#ifndef __packed
#define __packed __attribute__((packed))
#endif
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif

#include "drivers/net/wireless/realtek/rtlwifi/rtl8188ee/trx.h"

/* A descriptor with guard words around it: the setters must write only
** inside words [0, TX_DESC_SIZE/4); the guards (and ASan redzones) catch an
** out-of-word write. */
#define TX_WORDS (TX_DESC_SIZE / 4)   /* 16 */
#define RX_WORDS (RX_DESC_SIZE / 4)   /* 8  */
#define GUARD    4

typedef struct {
  u32    guard_lo[GUARD];
  __le32 desc[TX_WORDS];
  u32    guard_hi[GUARD];
} tx_buf;

static inline void tx_buf_init (tx_buf *b)
{
  int i;
  for (i = 0; i < GUARD; i++) {
    b->guard_lo[i] = 0xA5A5A5A5u;
    b->guard_hi[i] = 0x5A5A5A5Au;
  }
  memset (b->desc, 0, sizeof b->desc);
}
static inline void tx_buf_check_guards (hegel_testcase *tc, tx_buf *b, const char *who)
{
  int i;
  for (i = 0; i < GUARD; i++) {
    HEGEL_ASSERT (b->guard_lo[i] == 0xA5A5A5A5u, "%s wrote below the descriptor", who);
    HEGEL_ASSERT (b->guard_hi[i] == 0x5A5A5A5Au, "%s wrote past the descriptor", who);
  }
}

/* Highest descriptor word a setter leaves non-zero, after one call on a
** zeroed descriptor.  -1 if it touched nothing. */
static inline int tx_buf_top_word (tx_buf *b)
{
  int i, top = -1;
  for (i = 0; i < TX_WORDS; i++)
    if (le32_to_cpu (b->desc[i]) != 0)
      top = i;
  return top;
}

/* Fork mode, n cases, every distinct failure reported; exit 1 on failure. */
static void rtl_run (void (*fn) (hegel_testcase *), uint64_t n)
{
  hegel_run_options o;
  memset (&o, 0, sizeof o);
  o.test_cases = n;
  o.report_multiple = 1;
  if (hegel_run_test_with (fn, &o))
    exit (1);
}

#endif /* RTL_TRX_HARNESS_H */
