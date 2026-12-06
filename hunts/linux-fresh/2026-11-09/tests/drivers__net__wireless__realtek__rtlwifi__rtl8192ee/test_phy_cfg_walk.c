/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee phy.c: the configuration-table walkers
**   phy_config_bb_with_hdr_file(hw, BASEBAND_CONFIG_PHY_REG / _AGC_TAB)
**   rtl92ee_phy_config_rf_with_headerfile(hw, RF90_PATH_A / _B)
** run over GENERATED tables (this test defines the RTL8192EE_*_ARRAY
** symbols itself instead of linking table.c).  Table format, as table.c
** uses it: (addr, value) pairs; a pair whose first word is >= 0xcdcdcdcd
** opens a conditional block:
**     (COND, 0xABCD)  pairs...  [(0xCDCDCDCD, 0xCDCD)  pairs...]  (COND, 0xDEAD)
** "if COND holds for this board (board type / interface / platform fields,
** _check_condition) write the first pairs, else the pairs after ELSE".
** Plain BB pairs with addresses 0xf9..0xfe are delays (no write); RF
** addresses 0xfe / 0xffe likewise; AGC writes every pair.
**
** Property: the sequence of register writes the walker makes equals the
** model's, computed from the generated block structure.
**   walk_shipped        every block has an ELSE (as every block of the
**                       shipped tables does).
**   walk_optional_else  blocks may omit the ELSE part: then a false
**                       condition writes nothing for the block and the
**                       pairs after its END are written as usual. */
#include "kshim.h"
#include "rtl8192ee/phy.c"
#include "rtl8192ee/rf.c"
#include "rtl_harness.h"
#include "extra_phy.h"

u32 RTL8192EE_PHY_REG_ARRAY[RTL8192EE_PHY_REG_ARRAY_LEN];
u32 RTL8192EE_PHY_REG_ARRAY_PG[RTL8192EE_PHY_REG_ARRAY_PG_LEN];
u32 RTL8192EE_RADIOA_ARRAY[RTL8192EE_RADIOA_ARRAY_LEN];
u32 RTL8192EE_RADIOB_ARRAY[RTL8192EE_RADIOB_ARRAY_LEN];
u32 RTL8192EE_MAC_ARRAY[RTL8192EE_MAC_ARRAY_LEN];
u32 RTL8192EE_AGC_TAB_ARRAY[RTL8192EE_AGC_TAB_ARRAY_LEN];

#define PH_LOG_MAX 1024

struct ph_w { u32 addr; u32 data; int path; };

static struct ph_w ph_log[PH_LOG_MAX];
static int ph_nlog;
static struct ph_w ph_want[PH_LOG_MAX];
static int ph_nwant;

static void ph_record(struct ph_w *v, int *n, u32 addr, u32 data, int path)
{
  if (*n < PH_LOG_MAX) {
    v[*n].addr = addr;
    v[*n].data = data;
    v[*n].path = path;
  }
  (*n)++;
}

static void ph_log_set_bbreg(struct ieee80211_hw *hw, u32 addr, u32 mask, u32 data)
{
  ph_record(ph_log, &ph_nlog, addr, data, -1);
  rh_set_bbreg(hw, addr, mask, data);
}

static void ph_log_set_rfreg(struct ieee80211_hw *hw, enum radio_path path, u32 addr,
                             u32 mask, u32 data)
{
  ph_record(ph_log, &ph_nlog, addr, data, (int)path);
  rh_set_rfreg(hw, path, addr, mask, data);
}

/* ---- the table generator and its model ---- */

enum { PH_T_PHY, PH_T_AGC, PH_T_RFA, PH_T_RFB };

struct ph_gen {
  int kind;
  u32 *arr;
  int npairs;
  int at;               /* next pair index */
  u8 board;
  u32 intf;
};

static void ph_emit(struct ph_gen *g, u32 v1, u32 v2)
{
  g->arr[2 * g->at] = v1;
  g->arr[2 * g->at + 1] = v2;
  g->at++;
}

static bool ph_cond_holds(const struct ph_gen *g, u32 cond)
{
  u32 b = cond & 0xFF, f = (cond >> 8) & 0xFF, p = (cond >> 16) & 0xFF;

  if (cond == 0xCDCDCDCD)
    return true;
  if (b != g->board && b != 0xFF)
    return false;
  if ((g->intf & f) == 0 && f != 0x07)
    return false;
  if ((0x08 & p) == 0 && p != 0x0F)
    return false;
  return true;
}

static u32 ph_draw_cond(hegel_testcase *tc, const struct ph_gen *g)
{
  static const u32 intfs[] = { 0x07, 0x01, 0x02, 0x03, 0x00 };
  static const u32 plats[] = { 0x0F, 0x08, 0x01, 0x09 };
  u32 board, intf, plat;

  switch (hegel_draw_int(tc, 0, 2)) {
  case 0: board = g->board; break;
  case 1: board = 0xFF; break;
  default: board = (u32)(g->board + 1) & 0x7F; break;
  }
  intf = intfs[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(intfs) - 1)];
  plat = plats[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(plats) - 1)];
  return 0xFF000000u | (plat << 16) | (intf << 8) | board;
}

static bool ph_is_marker(u32 v)
{
  return v == 0xDEAD || v == 0xCDEF || v == 0xCDCD;
}

/* Is a plain pair with this address a write? */
static bool ph_writes(const struct ph_gen *g, u32 addr)
{
  if (g->kind == PH_T_PHY)
    return !(addr >= 0xf9 && addr <= 0xfe);
  if (g->kind == PH_T_AGC)
    return true;
  return addr != 0xfe && addr != 0xffe;
}

static int ph_path(const struct ph_gen *g)
{
  return g->kind == PH_T_RFA ? RF90_PATH_A : g->kind == PH_T_RFB ? RF90_PATH_B : -1;
}

/* A plain pair, drawn; emitted, and recorded in the model when `live`. */
static void ph_plain(hegel_testcase *tc, struct ph_gen *g, bool live)
{
  u32 addr, data;

  if (g->kind == PH_T_RFA || g->kind == PH_T_RFB) {
    switch (hegel_draw_int(tc, 0, 7)) {
    case 0: addr = 0xfe; break;
    case 1: addr = 0xffe; break;
    default: addr = (u32)hegel_draw_int(tc, 0, 0xff); break;
    }
    data = (u32)hegel_draw_int(tc, 0, 0xFFFFF);
  } else {
    if (hegel_draw_int(tc, 0, 7) == 0)
      addr = (u32)hegel_draw_int(tc, 0xf9, 0xfe);
    else
      addr = 0x800 + 4 * (u32)hegel_draw_int(tc, 0, 0x1FF);
    data = (u32)hegel_draw_u64(tc, 0, 0xFFFFFFFFu);
  }
  if (ph_is_marker(data))
    data ^= 0x10000;
  ph_emit(g, addr, data);
  if (live && ph_writes(g, addr))
    ph_record(ph_want, &ph_nwant, addr, data, ph_path(g));
}

static void ph_gen_table(hegel_testcase *tc, struct ph_gen *g, bool always_else)
{
  int nitems = hegel_draw_int(tc, 0, 24);
  int it, k;

  for (it = 0; it < nitems; it++) {
    int left = g->npairs - g->at;

    hegel_start_span(tc, HEGEL_SPAN_LIST_ELEMENT);
    if (left >= 4 && hegel_draw_bool(tc)) {
      u32 cond = ph_draw_cond(tc, g);
      bool has_else = always_else ? true : hegel_draw_bool(tc);
      bool take = ph_cond_holds(g, cond);
      int room = left - 2 - (has_else ? 1 : 0);
      int nthen = hegel_draw_int(tc, 0, room < 3 ? room : 3);
      int nelse = 0;

      room -= nthen;
      if (has_else)
        nelse = hegel_draw_int(tc, 0, room < 3 ? room : 3);
      ph_emit(g, cond, 0xABCD);
      for (k = 0; k < nthen; k++)
        ph_plain(tc, g, take);
      if (has_else) {
        ph_emit(g, 0xCDCDCDCD, 0xCDCD);
        for (k = 0; k < nelse; k++)
          ph_plain(tc, g, !take);
      }
      ph_emit(g, cond, 0xDEAD);
    } else if (left >= 1) {
      ph_plain(tc, g, true);
    }
    hegel_stop_span(tc, 0);
  }
  /* Deterministic plain padding up to the fixed table length. */
  for (k = 0; g->at < g->npairs; k++) {
    u32 addr = (g->kind == PH_T_RFA || g->kind == PH_T_RFB) ? (u32)(k % 0xF0)
                                                           : 0x800 + 4 * (u32)(k % 0x100);

    ph_emit(g, addr, (u32)k + 1);
    if (ph_writes(g, addr))
      ph_record(ph_want, &ph_nwant, addr, (u32)k + 1, ph_path(g));
  }
}

static void ph_walk(hegel_testcase *tc, bool always_else)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rh_adapter *a = rh_adapter_of(hw);
  struct ph_gen g;
  int i, n;
  char note[128];

  memset(&g, 0, sizeof g);
  g.kind = hegel_draw_int(tc, PH_T_PHY, PH_T_RFB);
  g.board = (u8)hegel_draw_int(tc, 0, 4);
  g.intf = (u32)hegel_draw_int(tc, INTF_PCI, INTF_USB);
  rtl_efuse(rtlpriv)->board_type = g.board;
  rtl_hal(rtlpriv)->interface = (enum intf_type)g.intf;
  switch (g.kind) {
  case PH_T_PHY:
    g.arr = RTL8192EE_PHY_REG_ARRAY;
    g.npairs = RTL8192EE_PHY_REG_ARRAY_LEN / 2;
    break;
  case PH_T_AGC:
    g.arr = RTL8192EE_AGC_TAB_ARRAY;
    g.npairs = RTL8192EE_AGC_TAB_ARRAY_LEN / 2;
    break;
  case PH_T_RFA:
    g.arr = RTL8192EE_RADIOA_ARRAY;
    g.npairs = RTL8192EE_RADIOA_ARRAY_LEN / 2;
    break;
  default:
    g.arr = RTL8192EE_RADIOB_ARRAY;
    g.npairs = RTL8192EE_RADIOB_ARRAY_LEN / 2;
    break;
  }
  ph_nwant = 0;
  ph_nlog = 0;
  hegel_start_span(tc, HEGEL_SPAN_LIST);
  ph_gen_table(tc, &g, always_else);
  hegel_stop_span(tc, 0);

  snprintf(note, sizeof note, "table %d, board %u, interface %u, %d writes expected", g.kind,
           g.board, g.intf, ph_nwant);
  hegel_note(tc, note);

  a->ops.set_bbreg = ph_log_set_bbreg;
  a->ops.set_rfreg = ph_log_set_rfreg;
  switch (g.kind) {
  case PH_T_PHY:
    phy_config_bb_with_hdr_file(hw, BASEBAND_CONFIG_PHY_REG);
    break;
  case PH_T_AGC:
    phy_config_bb_with_hdr_file(hw, BASEBAND_CONFIG_AGC_TAB);
    break;
  case PH_T_RFA:
    rtl92ee_phy_config_rf_with_headerfile(hw, RF90_PATH_A);
    break;
  default:
    rtl92ee_phy_config_rf_with_headerfile(hw, RF90_PATH_B);
    break;
  }

  n = ph_nlog < ph_nwant ? ph_nlog : ph_nwant;
  for (i = 0; i < n && i < PH_LOG_MAX; i++)
    HEGEL_ASSERT(ph_log[i].addr == ph_want[i].addr && ph_log[i].data == ph_want[i].data &&
                 ph_log[i].path == ph_want[i].path,
                 "write #%d: walker (0x%x, 0x%x, path %d), model (0x%x, 0x%x, path %d)", i,
                 ph_log[i].addr, ph_log[i].data, ph_log[i].path, ph_want[i].addr,
                 ph_want[i].data, ph_want[i].path);
  HEGEL_ASSERT(ph_nlog == ph_nwant, "walker made %d writes, model %d", ph_nlog, ph_nwant);
  rh_free(hw);
}

static void test_walk_shipped(hegel_testcase *tc)
{
  ph_walk(tc, true);
}

static void test_walk_optional_else(hegel_testcase *tc)
{
  ph_walk(tc, false);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_walk_shipped, 1000);
  rc |= hegel_run_test_result_n(test_walk_optional_else, 1000);
  return rc;
}
