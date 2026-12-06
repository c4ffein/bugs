/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/types.h> (H30 shim for drivers/pinctrl/ultrarisc). */
#ifndef UR_SHIM_TYPES_H
#define UR_SHIM_TYPES_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
struct list_head { struct list_head *next, *prev; };
#ifndef __iomem
#define __iomem
#endif
/* IS_ENABLED: every CONFIG_ option used through it here is off. */
#define IS_ENABLED(option) 0
#include <linux/bug.h>
#endif
