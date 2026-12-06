/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A minimal display-core world for dc/dml/dcn10/dcn10_fpu.c.
**
** The DML table structs (struct _vcs_dpi_ip_params_st,
** struct _vcs_dpi_soc_bounding_box_st) and the ASIC revision macros are the
** real kernel headers (DCN_MODE_STRUCTS_H, DCN_ASIC_ID_H, by path).  struct
** dc and the structures it points to are reduced to the fields the file
** touches, each surrounded by guard bytes so that a write anywhere else
** shows up (the frame tests compare whole structs byte for byte).
** ASSERT counts; dc_assert_fp_enabled ASSERTs unless the FP depth counter
** (dcn_w.fp_depth, what DC_FP_START raises) is >= 1, as amdgpu_dm's does. */
#ifndef DCN10_WORLD_H
#define DCN10_WORLD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include DCN_MODE_STRUCTS_H
#include DCN_ASIC_ID_H

struct dcn_world {
  int asserts;
  const char *assert_site;
  int fp_depth;
  int fp_checks;
};
static struct dcn_world dcn_w;

#define DCN__STR2(x) #x
#define DCN__STR(x)  DCN__STR2(x)
#define ASSERT(expr) do { if (!(expr)) { if (!dcn_w.asserts) \
  dcn_w.assert_site = __FILE__ ":" DCN__STR (__LINE__) ": " #expr; dcn_w.asserts++; } } while (0)

static inline void dc_assert_fp_enabled (void)
{
  dcn_w.fp_checks++;
  ASSERT (dcn_w.fp_depth >= 1);
}

/* dc/inc/dcn_calcs.h */
#define ddr4_dram_width 64

enum dce_version {
  DCE_VERSION_UNKNOWN = -1,
  DCN_VERSION_1_0 = 20,
  DCN_VERSION_1_01,
  DCN_VERSION_2_0,
};

struct dc_asic_id {
  uint32_t chip_family;
  uint32_t pad0;
  uint32_t hw_internal_rev;
  uint32_t pad1;
  uint32_t vram_width;
  uint32_t pad2;
};

struct dc_context {
  int pad0;
  enum dce_version dce_version;
  int pad1;
  struct dc_asic_id asic_id;
  int pad2;
};

struct dcn_soc_bounding_box {
  float pad0[4];
  float urgent_latency;
  float pad1[4];
  float fabric_and_dram_bandwidth_vmax0p9;
  float fabric_and_dram_bandwidth_vnom0p8;
  float fabric_and_dram_bandwidth_vmid0p72;
  float fabric_and_dram_bandwidth_vmin0p65;
  float pad2[4];
  int number_of_channels;
  int pad3;
  float dram_clock_change_latency;
  float pad4[4];
};

struct dcn_ip_params {
  float pad0[4];
  int max_num_dpp;
  float pad1[4];
};

struct display_mode_lib {
  struct _vcs_dpi_ip_params_st ip;
  struct _vcs_dpi_soc_bounding_box_st soc;
  unsigned char pad[32];
};

struct dc_debug_options {
  unsigned char pad0[8];
  bool disable_dmcu;
  unsigned char pad1[8];
};

struct dc {
  unsigned char pad0[8];
  struct dc_context *ctx;
  struct dcn_soc_bounding_box *dcn_soc;
  struct dcn_ip_params *dcn_ip;
  struct display_mode_lib dml;
  struct dc_debug_options debug;
  unsigned char pad1[8];
};

#endif /* DCN10_WORLD_H */
