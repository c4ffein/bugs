/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for dc/inc/hw/opp.h (+ the few dc_hw_types.h / hw_shared.h
** types dcn20_opp.c needs).  Enum constants carry the kernel's values
** (v7.4-rc2) so the register fields programmed match the hardware's. */
#ifndef SHIM_OPP_H
#define SHIM_OPP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

struct dc_context;
struct bit_depth_reduction_params;
struct clamping_and_pixel_encoding_params;
struct dc_crtc_timing;
struct mpcc;

enum dc_color_space { COLOR_SPACE_UNKNOWN, COLOR_SPACE_SRGB };
enum signal_type { SIGNAL_TYPE_NONE = 0 };

enum dc_color_depth {
  COLOR_DEPTH_UNDEFINED,
  COLOR_DEPTH_666,
  COLOR_DEPTH_888,
  COLOR_DEPTH_101010,
  COLOR_DEPTH_121212,
  COLOR_DEPTH_141414,
  COLOR_DEPTH_161616,
  COLOR_DEPTH_999,
  COLOR_DEPTH_111111,
  COLOR_DEPTH_COUNT
};

enum dc_pixel_encoding {
  PIXEL_ENCODING_UNDEFINED,
  PIXEL_ENCODING_RGB,
  PIXEL_ENCODING_YCBCR422,
  PIXEL_ENCODING_YCBCR444,
  PIXEL_ENCODING_YCBCR420,
  PIXEL_ENCODING_COUNT
};

enum test_pattern_dyn_range {
  TEST_PATTERN_DYN_RANGE_VESA = 0,
  TEST_PATTERN_DYN_RANGE_CEA
};

enum test_pattern_mode {
  TEST_PATTERN_MODE_COLORSQUARES_RGB = 0,
  TEST_PATTERN_MODE_COLORSQUARES_YCBCR601,
  TEST_PATTERN_MODE_COLORSQUARES_YCBCR709,
  TEST_PATTERN_MODE_VERTICALBARS,
  TEST_PATTERN_MODE_HORIZONTALBARS,
  TEST_PATTERN_MODE_SINGLERAMP_RGB,
  TEST_PATTERN_MODE_DUALRAMP_RGB,
  TEST_PATTERN_MODE_XR_BIAS_RGB
};

enum test_pattern_color_format {
  TEST_PATTERN_COLOR_FORMAT_BPC_6 = 0,
  TEST_PATTERN_COLOR_FORMAT_BPC_8,
  TEST_PATTERN_COLOR_FORMAT_BPC_10,
  TEST_PATTERN_COLOR_FORMAT_BPC_12
};

enum controller_dp_test_pattern {
  CONTROLLER_DP_TEST_PATTERN_D102 = 0,
  CONTROLLER_DP_TEST_PATTERN_SYMBOLERROR,
  CONTROLLER_DP_TEST_PATTERN_PRBS7,
  CONTROLLER_DP_TEST_PATTERN_COLORSQUARES,
  CONTROLLER_DP_TEST_PATTERN_VERTICALBARS,
  CONTROLLER_DP_TEST_PATTERN_HORIZONTALBARS,
  CONTROLLER_DP_TEST_PATTERN_COLORRAMP,
  CONTROLLER_DP_TEST_PATTERN_VIDEOMODE,
  CONTROLLER_DP_TEST_PATTERN_RESERVED_8,
  CONTROLLER_DP_TEST_PATTERN_RESERVED_9,
  CONTROLLER_DP_TEST_PATTERN_RESERVED_A,
  CONTROLLER_DP_TEST_PATTERN_COLORSQUARES_CEA,
  CONTROLLER_DP_TEST_PATTERN_SOLID_COLOR
};

enum controller_dp_color_space {
  CONTROLLER_DP_COLOR_SPACE_RGB,
  CONTROLLER_DP_COLOR_SPACE_YCBCR601,
  CONTROLLER_DP_COLOR_SPACE_YCBCR709,
  CONTROLLER_DP_COLOR_SPACE_UDEFINED
};

struct tg_color {
  /* Maximum 10 bits color value */
  uint16_t color_r_cr;
  uint16_t color_g_y;
  uint16_t color_b_cb;
};

struct mpc_tree {
  int opp_id;
  struct mpcc *opp_list;
};

struct dcn_opp_reg_state {
  uint32_t dpg_control;
  uint32_t fmt_control;
  uint32_t oppbuf_control;
  uint32_t opp_pipe_control;
  uint32_t opp_pipe_crc_control;
  uint32_t opp_abm_control;
  uint32_t dscrm_dsc_forward_config;
};

struct opp_funcs;

struct output_pixel_processor {
  struct dc_context *ctx;
  uint32_t inst;
  struct mpc_tree mpc_tree_params;
  const struct opp_funcs *funcs;
  uint32_t dyn_expansion;
};

struct opp_funcs {
  void (*opp_set_dyn_expansion) (struct output_pixel_processor *opp,
                                 enum dc_color_space color_sp,
                                 enum dc_color_depth color_dpth,
                                 enum signal_type signal);
  void (*opp_program_fmt) (struct output_pixel_processor *opp,
                           struct bit_depth_reduction_params *fmt_bit_depth,
                           struct clamping_and_pixel_encoding_params *clamping);
  void (*opp_program_bit_depth_reduction) (struct output_pixel_processor *opp,
                                           const struct bit_depth_reduction_params *params);
  void (*opp_program_stereo) (struct output_pixel_processor *opp, bool enable,
                              const struct dc_crtc_timing *timing);
  void (*opp_pipe_clock_control) (struct output_pixel_processor *opp, bool enable);
  void (*opp_set_disp_pattern_generator) (struct output_pixel_processor *opp,
                                          enum controller_dp_test_pattern test_pattern,
                                          enum controller_dp_color_space color_space,
                                          enum dc_color_depth color_depth,
                                          const struct tg_color *solid_color,
                                          int width, int height, int offset,
                                          bool disable_dyn_exp_for_test_pattern);
  void (*opp_program_dpg_dimensions) (struct output_pixel_processor *opp,
                                      uint32_t width, uint32_t height);
  bool (*dpg_is_blanked) (struct output_pixel_processor *opp);
  bool (*dpg_is_pending) (struct output_pixel_processor *opp);
  void (*opp_dpg_set_blank_color) (struct output_pixel_processor *opp,
                                   const struct tg_color *color);
  void (*opp_destroy) (struct output_pixel_processor **opp);
  void (*opp_program_left_edge_extra_pixel) (struct output_pixel_processor *opp,
                                             enum dc_pixel_encoding pixel_encoding,
                                             bool is_primary);
  uint32_t (*opp_get_left_edge_extra_pixel_count) (struct output_pixel_processor *opp,
                                                   enum dc_pixel_encoding pixel_encoding,
                                                   bool is_primary);
  void (*opp_read_reg_state) (struct output_pixel_processor *opp,
                              struct dcn_opp_reg_state *opp_reg_state);
};

#endif
