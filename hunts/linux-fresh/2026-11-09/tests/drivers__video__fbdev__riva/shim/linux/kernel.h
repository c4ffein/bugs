/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/kernel.h>: just what riva_hw.c / nv_driver.c use. */
#ifndef RIVA_SHIM_KERNEL_H
#define RIVA_SHIM_KERNEL_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdbool.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

#define KERN_INFO    ""
#define KERN_ERR     ""
#define KERN_WARNING ""
#define KERN_DEBUG   ""
#define printk(...)  ((void) 0)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)

/* glibc's <endian.h> always defines __BIG_ENDIAN (as 4321); the kernel only
** defines it on big-endian targets, and riva_hw.h / riva_tbl.h test it with
** #ifdef.  We model a little-endian (x86) kernel. */
#undef __BIG_ENDIAN
#endif
