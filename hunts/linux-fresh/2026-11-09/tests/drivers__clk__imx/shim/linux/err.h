/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_ERR_H
#define SHIM_LINUX_ERR_H
#include <linux/types.h>
#include <linux/errno.h>
#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long) (x) >= (unsigned long) -MAX_ERRNO)
static inline void * ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void * ptr) { return (long) ptr; }
static inline bool IS_ERR (const void * ptr) { return IS_ERR_VALUE ((unsigned long) ptr); }
static inline bool IS_ERR_OR_NULL (const void * ptr) { return !ptr || IS_ERR (ptr); }
static inline void * ERR_CAST (const void * ptr) { return (void *) ptr; }
#endif
