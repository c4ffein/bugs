/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/minmax.h>: plain GNU-C min/max (no type checking). */
#ifndef KSHIM_MINMAX_H
#define KSHIM_MINMAX_H
#define min(a, b)  ({ __typeof__ (a) _ka = (a); __typeof__ (b) _kb = (b); _ka < _kb ? _ka : _kb; })
#define max(a, b)  ({ __typeof__ (a) _ka = (a); __typeof__ (b) _kb = (b); _ka > _kb ? _ka : _kb; })
#define min_t(t, a, b) ({ t _ka = (a); t _kb = (b); _ka < _kb ? _ka : _kb; })
#define max_t(t, a, b) ({ t _ka = (a); t _kb = (b); _ka > _kb ? _ka : _kb; })
#define umin(a, b) min_t (unsigned long long, a, b)
#define umax(a, b) max_t (unsigned long long, a, b)
#define clamp(v, lo, hi) min (max (v, lo), hi)
#define clamp_t(t, v, lo, hi) min_t (t, max_t (t, v, lo), hi)
#define swap(a, b) do { __typeof__ (a) _kt = (a); (a) = (b); (b) = _kt; } while (0)
#endif
