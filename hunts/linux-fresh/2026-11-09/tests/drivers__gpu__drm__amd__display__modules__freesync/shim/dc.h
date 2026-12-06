/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for amd/display/dc/dc.h: the few DC types freesync.c touches,
** with the field types of the real ones (uint32_t timing fields, a 32-byte
** sb[] in dc_info_packet).  enum signal_type and dc_is_*_signal() come from
** the real include/signal_types.h; struct mod_vrr_params and friends from
** the real modules/inc/mod_freesync.h. */
#ifndef FS_SHIM_DC_H
#define FS_SHIM_DC_H

#include "dm_services.h"
#include "signal_types.h"

struct dc_crtc_timing {
  uint32_t h_total;
  uint32_t v_total;
  uint32_t v_front_porch;
  uint32_t pix_clk_100hz;
  uint32_t min_refresh_in_uhz;
  uint32_t max_refresh_in_uhz;
};

struct dc_crtc_timing_adjust {
  uint32_t v_total_min;
  uint32_t v_total_max;
  uint32_t v_total_mid;
  uint32_t v_total_mid_frame_num;
  uint32_t allow_otg_v_count_halt;
  uint8_t timing_adjust_pending;
};

struct dc_caps {
  uint32_t max_v_total;
  bool vtotal_limited_by_fp2;
};

struct dc;
struct dc_context { struct dc *dc; };
struct dc {
  struct dc_caps caps;
  struct dc_context *ctx;
};

struct dc_stream_state {
  struct dc_context *ctx;
  struct dc_crtc_timing timing;
  enum signal_type signal;
  bool freesync_on_desktop;
};

struct dc_plane_flip_time { unsigned int prev_update_time_in_us; };
struct dc_plane_state { struct dc_plane_flip_time time; };

enum dc_infoframe_type { DC_HDMI_INFOFRAME_TYPE_SPD = 0x83 };

struct dc_info_packet {
  bool valid;
  uint8_t hb0;
  uint8_t hb1;
  uint8_t hb2;
  uint8_t hb3;
  uint8_t sb[32];
};

#endif
