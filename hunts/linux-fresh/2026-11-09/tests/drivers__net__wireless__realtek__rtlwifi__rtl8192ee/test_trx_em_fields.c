/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee early-mode header (trx.h set_earlymode_*): the 8-byte header
** _rtl92ee_insert_emcontent() writes in front of an AMPDU frame carries a
** packet count and five length fields; each setter must write only its own
** field (fields_check.h: last-write-wins readback, foreign bits untouched).
**
** Second property: the lengths _rtl92ee_insert_emcontent() computes are
** recoverable from the header it writes, i.e. the header is a faithful
** encoding of (empkt_num, len0, len1, len2 = len2_1 | len2_2 << 4, len3, len4)
** for lengths that fit the field widths.  Note: early mode is disabled for
** this chip in sw.c (earlymode_enable = false), so a failure here is latent. */
#include "kshim.h"
#include "rtl8192ee/trx.h"
#include "fields_check.h"

#define S(name) { #name, name, 0, 0, 0 }

static struct fc_setter em[] = {
  S(set_earlymode_pktnum), S(set_earlymode_len0),   S(set_earlymode_len1),
  S(set_earlymode_len2_1), S(set_earlymode_len2_2), S(set_earlymode_len3),
  S(set_earlymode_len4),
};
#define N_EM ((int)ARRAY_SIZE(em))

static void test_em_fields(hegel_testcase *tc)
{
  fc_check(tc, em, N_EM, 2);
}

/* Write a full header the way _rtl92ee_insert_emcontent() does (all six
** values, in its order) and read every field back through the measured
** footprints. */
static void test_em_header_roundtrip(hegel_testcase *tc)
{
  __le32 h[2] = { 0, 0 };
  u32 v[7], got[7];
  int i;
  char note[96];

  for (i = 0; i < N_EM; i++) {
    v[i] = (u32)hegel_draw_u64(tc, 0, fc_width_max(em[i].mask));
    snprintf(note, sizeof note, "%s = 0x%x", em[i].name, v[i]);
    hegel_note(tc, note);
  }
  for (i = 0; i < N_EM; i++)
    em[i].fn(h, v[i]);
  for (i = 0; i < N_EM; i++) {
    got[i] = (h[em[i].dw] & em[i].mask) >> __builtin_ctz(em[i].mask);
    HEGEL_ASSERT(got[i] == v[i], "%s reads 0x%x after writing the whole header, wrote 0x%x",
                 em[i].name, got[i], v[i]);
  }
}

int main(void)
{
  int rc = 0;

  fc_measure(em, N_EM, 2);
  rc |= hegel_run_test_result_n(test_em_fields, 1000);
  rc |= hegel_run_test_result_n(test_em_header_roundtrip, 500);
  return rc;
}
