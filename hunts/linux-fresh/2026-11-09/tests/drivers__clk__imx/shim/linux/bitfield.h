/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: FIELD_* with the kernel's semantics (shift by the mask's lowest
** set bit; FIELD_PREP masks the result), without its compile-time checks. */
#ifndef SHIM_LINUX_BITFIELD_H
#define SHIM_LINUX_BITFIELD_H
#include <linux/bits.h>
#define __bf_shf(x) (__builtin_ffsll ((long long) (x)) - 1)
#define FIELD_MAX(_mask)        ((__typeof__ (_mask)) ((_mask) >> __bf_shf (_mask)))
#define FIELD_PREP(_mask, _val) \
  ((__typeof__ (_mask)) (((__typeof__ (_mask)) (_val) << __bf_shf (_mask)) & (_mask)))
#define FIELD_GET(_mask, _reg)  \
  ((__typeof__ (_mask)) (((_reg) & (_mask)) >> __bf_shf (_mask)))
#define FIELD_FIT(_mask, _val)  \
  (!((((__typeof__ (_mask)) (_val)) << __bf_shf (_mask)) & ~(_mask)))
#endif
