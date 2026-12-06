/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/bitfield.h>: same results for valid
** (non-zero, contiguous) masks; no compile-time checks. */
#ifndef UR_SHIM_BITFIELD_H
#define UR_SHIM_BITFIELD_H
#include <linux/types.h>
#include <linux/bits.h>
#define __ur_shf(m) __builtin_ctzll((unsigned long long)(m))
#define FIELD_GET(m, r)  ((typeof(m))(((r) & (m)) >> __ur_shf(m)))
#define FIELD_PREP(m, v) ((typeof(m))(((typeof(m))(v) << __ur_shf(m)) & (m)))
#define FIELD_MODIFY(m, p, v) \
  (*(p) = (*(p) & ~(m)) | (((typeof(m))(v) << __ur_shf(m)) & (m)))
#define field_get(m, r)  (((r) & (m)) >> __ur_shf(m))
#define field_prep(m, v) ((((typeof(m))(v)) << __ur_shf(m)) & (m))
#endif
