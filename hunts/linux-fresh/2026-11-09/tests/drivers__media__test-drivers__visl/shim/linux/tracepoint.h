/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Tracepoints compile to empty inline functions: DEFINE_EVENT gives
** trace_<name>(proto) {}, the event classes vanish. */
#ifndef KSHIM_LINUX_TRACEPOINT_H
#define KSHIM_LINUX_TRACEPOINT_H
#include <kshim.h>
#define TP_PROTO(...) __VA_ARGS__
#define TP_ARGS(...)  __VA_ARGS__
#define DECLARE_EVENT_CLASS(...)
#define DEFINE_EVENT(template, name, proto, args) \
  static inline void trace_##name (proto) { }
#endif
