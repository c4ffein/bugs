/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Every register an opp2_* entry point accesses must be in the register list
** the resource files build the opp with (OPP_REG_LIST_DCN20 for DCN 2.0/2.1,
** OPP_REG_LIST_DCN30 for DCN 3.0/3.01/3.03/3.1x, both constructed through
** dcn20_opp_construct).  A register the list omits has offset 0, so the access
** goes to MMIO offset 0 instead of the OPP's register.  Also: every field
** used has a non-zero mask in OPP_MASK_SH_LIST_DCN20, and opp2_read_reg_state
** reports the current contents of the registers it names.
**
** One assert per entry point, so each failing one shrinks as its own bug. */
#include "opp_harness.h"

static void exercise (hegel_testcase *tc, const struct dcn20_opp_registers *regs,
                      const char *list)
{
  struct output_pixel_processor *opp = h_setup (regs);
  h_draw_regfile (tc);
  int which = hegel_draw_int (tc, 0, 7);
  char note[64];
  snprintf (note, sizeof note, "list=%s entry=%d", list, which);
  hegel_note (tc, note);

  switch (which) {
  case 0: {
    enum controller_dp_test_pattern p = h_draw_pattern (tc);
    enum controller_dp_color_space cs = h_draw_cspace (tc);
    enum dc_color_depth d = h_draw_depth (tc);
    struct tg_color c = h_draw_color10 (tc);
    bool flag = hegel_draw_bool (tc);
    opp->funcs->opp_set_disp_pattern_generator (opp, p, cs, d, &c, 64, 64, 0, flag);
    HEGEL_ASSERT (fake_addr0_count == 0, "[%s] set_disp_pattern_generator(pattern %d) "
                  "accessed offset 0", list, p);
    break;
  }
  case 1:
    opp->funcs->opp_program_dpg_dimensions (opp, 1920, 1080);
    HEGEL_ASSERT (fake_addr0_count == 0, "[%s] program_dpg_dimensions accessed offset 0", list);
    break;
  case 2:
    (void) opp->funcs->dpg_is_blanked (opp);
    HEGEL_ASSERT (fake_addr0_count == 0, "[%s] dpg_is_blanked accessed offset 0", list);
    break;
  case 3:
    (void) opp->funcs->dpg_is_pending (opp);
    HEGEL_ASSERT (fake_addr0_count == 0, "[%s] dpg_is_pending accessed offset 0", list);
    break;
  case 4: {
    struct tg_color c = h_draw_color10 (tc);
    opp->funcs->opp_dpg_set_blank_color (opp, &c);
    HEGEL_ASSERT (fake_addr0_count == 0, "[%s] dpg_set_blank_color accessed offset 0", list);
    break;
  }
  case 5:
    opp->funcs->opp_program_left_edge_extra_pixel (opp, PIXEL_ENCODING_YCBCR422, false);
    HEGEL_ASSERT (fake_addr0_count == 0, "[%s] program_left_edge_extra_pixel accessed "
                  "offset 0", list);
    break;
  case 6: {
    struct dcn_opp_reg_state st;
    memset (&st, 0xa5, sizeof st);
    opp->funcs->opp_read_reg_state (opp, &st);
    HEGEL_ASSERT (fake_addr0_count == 0, "[%s] read_reg_state read offset 0 (%d register(s) "
                  "not in the list: the dump reports MMIO offset 0)", list, fake_addr0_count);
    HEGEL_ASSERT (st.dpg_control == fake_mmio[regs->DPG_CONTROL] &&
                  st.fmt_control == fake_mmio[regs->FMT_CONTROL] &&
                  st.opp_pipe_control == fake_mmio[regs->OPP_PIPE_CONTROL] &&
                  st.oppbuf_control == fake_mmio[regs->OPPBUF_CONTROL],
                  "[%s] read_reg_state does not report the register contents", list);
    break;
  }
  default:
    HEGEL_ASSERT (opp->funcs == &dcn20_opp_funcs && opp->inst == 0 &&
                  opp->mpc_tree_params.opp_id == 0 && opp->mpc_tree_params.opp_list == NULL &&
                  h_opp.regs == regs && h_opp.opp_shift == &h_shift &&
                  h_opp.opp_mask == &h_mask && opp->ctx == &h_ctx,
                  "[%s] dcn20_opp_construct left the opp inconsistent", list);
    break;
  }
  HEGEL_ASSERT (fake_zero_mask_count == 0, "[%s] entry %d used a field with a zero mask",
                list, which);
  HEGEL_ASSERT (fake_oob_count == 0, "[%s] fake address out of range", list);
}

static void test_reg_lists (hegel_testcase *tc)
{
  if (hegel_draw_bool (tc))
    exercise (tc, &h_regs_dcn30, "OPP_REG_LIST_DCN30");
  else
    exercise (tc, &h_regs_dcn20, "OPP_REG_LIST_DCN20");
}

int main (void)
{
  hegel_run_test_n (test_reg_lists, 1000);
  return 0;
}
