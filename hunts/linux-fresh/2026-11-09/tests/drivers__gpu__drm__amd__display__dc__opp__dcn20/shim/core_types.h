/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for dc/inc/core_types.h: only the dc / dc_context fields
** dcn20_opp.c touches. */
#ifndef SHIM_CORE_TYPES_H
#define SHIM_CORE_TYPES_H

#include "opp.h"

#ifndef container_of
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof (type, member)))
#endif

struct dc_debug_options {
  bool force_chroma_subsampling_1tap;
  bool disable_dynamic_expansion_for_test_pattern;
};

struct dc {
  struct dc_debug_options debug;
};

struct dc_context {
  struct dc *dc;
  void *cgs_device;
};

#endif
