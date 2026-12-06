/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: IQ-calibration helpers, four properties.
**
**   fill_a_model    _rtl92ee_phy_path_a_fill_iqk_matrix() writes path A's
**                   TX/RX IQ-imbalance fields (0xc80, 0xc4c, 0xc94, 0xc14,
**                   0xca0) as the calibration result row says: X and Y
**                   (10-bit, sign-extended) scaled by the old X in 0xc80
**                   bits 22..31.
**   fill_b_regs     _rtl92ee_phy_path_b_fill_iqk_matrix() is the same for
**                   path B: it must scale by path B's old X (0xc88 bits
**                   22..31), write path B's TX X into 0xc88 bits 0..9, and
**                   leave path A's 0xc80 alone (as rtl8192c, rtl8723be,
**                   rtl8192de, rtl8192du do for their path B).
**   simularity      _rtl92ee_phy_simularity_compare() never modifies the
**                   compared rows, only copies their values into row 3,
**                   and with every entry within MAX_TOLERANCE reports
**                   "similar" and leaves row 3 alone.
**   chnl_place      rtl92ee_get_rightchnlplace_for_iqk() maps 2.4 GHz to 0,
**                   the n-th 5 GHz channel of the table to n (1-based), and
**                   stays inside rtl_phy.iqk_matrix[IQK_MATRIX_SETTINGS_NUM].
** The baseband is the harness's (get/set_bbreg ops, data masked to the field). */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl8192ee/table.c"
#include "rtl_harness.h"
#include "extra_phy.h"

/* What the harness's set_bbreg does to a register. */
static u32 ph_setf(u32 reg, u32 mask, u32 data)
{
  return rh_mask_set(reg, mask, data);
}

static void ph_draw_row(hegel_testcase *tc, long row[8])
{
  int i;

  for (i = 0; i < 8; i++)
    row[i] = hegel_draw_int(tc, 0, 0x3FF);
}

static u8 ph_draw_candidate(hegel_testcase *tc)
{
  return hegel_draw_int(tc, 0, 4) == 4 ? 0xFF : (u8)hegel_draw_int(tc, 0, 3);
}

/* ---- fill_a_model ---- */

static void test_fill_a_model(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  long result[4][8];
  u8 fc = ph_draw_candidate(tc);
  bool ok = hegel_draw_bool(tc);
  bool txonly = hegel_draw_bool(tc);
  u32 c80, c4c, c94, c14, ca0;
  int i;

  memset(result, 0, sizeof result);
  for (i = 0; i < 4; i++)
    ph_draw_row(tc, result[i]);
  c80 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c4c = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c94 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c14 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  ca0 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  ph_bb_put(ROFDM0_XATXIQIMBALANCE, c80);
  ph_bb_put(ROFDM0_ECCATHRESHOLD, c4c);
  ph_bb_put(ROFDM0_XCTXAFE, c94);
  ph_bb_put(ROFDM0_XARXIQIMBALANCE, c14);
  ph_bb_put(ROFDM0_RXIQEXTANTA, ca0);

  if (fc != 0xFF && ok) {
    u32 oldval = (c80 >> 22) & 0x3FF;
    u32 x = ph_sx10((u32)result[fc][0]);
    u32 y = ph_sx10((u32)result[fc][1]);
    u32 tx0_c = (y * oldval) >> 8;

    c80 = ph_setf(c80, 0x3FF, (x * oldval) >> 8);
    c4c = ph_setf(c4c, BIT(31), ((x * oldval) >> 7) & 1);
    c94 = ph_setf(c94, 0xF0000000, (tx0_c & 0x3C0) >> 6);
    c80 = ph_setf(c80, 0x003F0000, tx0_c & 0x3F);
    c4c = ph_setf(c4c, BIT(29), ((y * oldval) >> 7) & 1);
    if (!txonly) {
      c14 = ph_setf(c14, 0x3FF, (u32)result[fc][2]);
      c14 = ph_setf(c14, 0xFC00, (u32)result[fc][3] & 0x3F);
      ca0 = ph_setf(ca0, 0xF0000000, ((u32)result[fc][3] >> 6) & 0xF);
    }
  }
  _rtl92ee_phy_path_a_fill_iqk_matrix(hw, ok, result, fc, txonly);
  HEGEL_ASSERT(ph_bb(ROFDM0_XATXIQIMBALANCE) == c80, "0xc80 = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_XATXIQIMBALANCE), c80);
  HEGEL_ASSERT(ph_bb(ROFDM0_ECCATHRESHOLD) == c4c, "0xc4c = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_ECCATHRESHOLD), c4c);
  HEGEL_ASSERT(ph_bb(ROFDM0_XCTXAFE) == c94, "0xc94 = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_XCTXAFE), c94);
  HEGEL_ASSERT(ph_bb(ROFDM0_XARXIQIMBALANCE) == c14, "0xc14 = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_XARXIQIMBALANCE), c14);
  HEGEL_ASSERT(ph_bb(ROFDM0_RXIQEXTANTA) == ca0, "0xca0 = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_RXIQEXTANTA), ca0);
  rh_free(hw);
}

/* ---- fill_b_regs ---- */

static void test_fill_b_regs(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  long result[4][8];
  u8 fc = (u8)hegel_draw_int(tc, 0, 3);
  bool txonly = hegel_draw_bool(tc);
  u32 c80, c88, c4c, c9c, c1c, c78;
  u32 oldval, x, y, tx1_c;
  char note[160];
  int i;

  memset(result, 0, sizeof result);
  for (i = 0; i < 4; i++)
    ph_draw_row(tc, result[i]);
  c80 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c88 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c4c = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c9c = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c1c = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  c78 = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  ph_bb_put(ROFDM0_XATXIQIMBALANCE, c80);
  ph_bb_put(ROFDM0_XBTXIQIMBALANCE, c88);
  ph_bb_put(ROFDM0_ECCATHRESHOLD, c4c);
  ph_bb_put(ROFDM0_XDTXAFE, c9c);
  ph_bb_put(ROFDM0_XBRXIQIMBALANCE, c1c);
  ph_bb_put(ROFDM0_AGCRSSITABLE, c78);
  snprintf(note, sizeof note, "row %u: X_B=0x%03lx Y_B=0x%03lx; 0xc80=0x%08x 0xc88=0x%08x",
           fc, result[fc][4], result[fc][5], c80, c88);
  hegel_note(tc, note);

  /* Path B's model: path B's registers, path B's old X. */
  oldval = (c88 >> 22) & 0x3FF;
  x = ph_sx10((u32)result[fc][4]);
  y = ph_sx10((u32)result[fc][5]);
  tx1_c = (y * oldval) >> 8;
  c88 = ph_setf(c88, 0x3FF, (x * oldval) >> 8);
  c4c = ph_setf(c4c, BIT(27), ((x * oldval) >> 7) & 1);
  c9c = ph_setf(c9c, 0xF0000000, (tx1_c & 0x3C0) >> 6);
  c88 = ph_setf(c88, 0x003F0000, tx1_c & 0x3F);
  c4c = ph_setf(c4c, BIT(25), ((y * oldval) >> 7) & 1);
  if (!txonly) {
    c1c = ph_setf(c1c, 0x3FF, (u32)result[fc][6]);
    c1c = ph_setf(c1c, 0xFC00, (u32)result[fc][7] & 0x3F);
    c78 = ph_setf(c78, 0xF0000000, ((u32)result[fc][7] >> 6) & 0xF);
  }

  _rtl92ee_phy_path_b_fill_iqk_matrix(hw, true, result, fc, txonly);
  HEGEL_ASSERT(ph_bb(ROFDM0_XATXIQIMBALANCE) == c80,
               "path B fill changed path A's 0xc80: 0x%08x -> 0x%08x",
               c80, ph_bb(ROFDM0_XATXIQIMBALANCE));
  HEGEL_ASSERT(ph_bb(ROFDM0_XBTXIQIMBALANCE) == c88, "0xc88 = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_XBTXIQIMBALANCE), c88);
  HEGEL_ASSERT(ph_bb(ROFDM0_ECCATHRESHOLD) == c4c, "0xc4c = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_ECCATHRESHOLD), c4c);
  HEGEL_ASSERT(ph_bb(ROFDM0_XDTXAFE) == c9c, "0xc9c = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_XDTXAFE), c9c);
  HEGEL_ASSERT(ph_bb(ROFDM0_XBRXIQIMBALANCE) == c1c, "0xc1c = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_XBRXIQIMBALANCE), c1c);
  HEGEL_ASSERT(ph_bb(ROFDM0_AGCRSSITABLE) == c78, "0xc78 = 0x%08x, model 0x%08x",
               ph_bb(ROFDM0_AGCRSSITABLE), c78);
  rh_free(hw);
}

/* ---- simularity ---- */

static long ph_signed_entry(long v, int i)
{
  if ((i & 1) && (v & 0x200))
    return (long)(s32)((u32)v | 0xFFFFFC00u);
  return v;
}

static void test_simularity(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  long result[4][8], before[4][8];
  int pair = hegel_draw_int(tc, 0, 2);
  u8 c1 = pair == 2 ? 1 : 0;
  u8 c2 = pair == 0 ? 1 : 2;
  bool near = hegel_draw_bool(tc);
  bool all_within = true, similar;
  int i, j;

  for (i = 0; i < 4; i++)
    ph_draw_row(tc, result[i]);
  if (near)       /* c2 = c1 plus small perturbations, kept 10-bit */
    for (j = 0; j < 8; j++)
      result[c2][j] = (result[c1][j] + hegel_draw_int(tc, -MAX_TOLERANCE, MAX_TOLERANCE))
                      & 0x3FF;
  for (j = 0; j < 8; j++) {
    long d = ph_signed_entry(result[c1][j], j) - ph_signed_entry(result[c2][j], j);

    if (d > MAX_TOLERANCE || d < -MAX_TOLERANCE)
      all_within = false;
  }
  memcpy(before, result, sizeof result);

  similar = _rtl92ee_phy_simularity_compare(hw, result, c1, c2);
  for (i = 0; i < 3; i++)
    for (j = 0; j < 8; j++)
      HEGEL_ASSERT(result[i][j] == before[i][j], "row %d entry %d changed", i, j);
  for (j = 0; j < 8; j++)
    HEGEL_ASSERT(result[3][j] == before[3][j] || result[3][j] == before[c1][j] ||
                 result[3][j] == before[c2][j],
                 "row 3 entry %d = %ld, from neither row %u nor row %u", j, result[3][j],
                 c1, c2);
  if (all_within) {
    HEGEL_ASSERT(similar, "rows %u and %u within tolerance but not similar", c1, c2);
    HEGEL_ASSERT(memcmp(result[3], before[3], sizeof result[3]) == 0,
                 "similar rows, yet row 3 changed");
  }
  rh_free(hw);
}

/* ---- chnl_place ---- */

static int ph_model_place(int ch)
{
  int n = 0, c;

  if (ch <= 14)
    return 0;
  for (c = 36; c <= 64; c += 2) {
    n++;
    if (c == ch)
      return n;
  }
  for (c = 100; c <= 140; c += 2) {
    n++;
    if (c == ch)
      return n;
  }
  for (c = 149; c <= 165; c += 2) {
    n++;
    if (c == ch)
      return n;
  }
  return 0;
}

static void test_chnl_place(hegel_testcase *tc)
{
  int ch = hegel_draw_int(tc, 0, 255);
  u8 got = rtl92ee_get_rightchnlplace_for_iqk((u8)ch);
  int want = ph_model_place(ch);

  HEGEL_ASSERT(got < IQK_MATRIX_SETTINGS_NUM, "channel %d -> place %u, past iqk_matrix", ch, got);
  HEGEL_ASSERT(got == want, "channel %d -> place %u, model %d", ch, got, want);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_fill_a_model, 1000);
  rc |= hegel_run_test_result_n(test_fill_b_regs, 1000);
  rc |= hegel_run_test_result_n(test_simularity, 1000);
  rc |= hegel_run_test_result_n(test_chnl_place, 500);
  return rc;
}
