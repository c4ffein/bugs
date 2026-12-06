/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for the kernel headers saa7164.h, saa7164-bus.c,
** saa7164-api.c and saa7164-cards.c include.  Every <linux/...> and
** <media/...> header the driver names is a one-line file in shim/ that
** includes this one, so the driver's own saa7164.h / -reg.h / -types.h are
** compiled unchanged from the kernel checkout.  Only what those files use
** is here: types, MMIO as plain memory, locks as no-ops, printk as a real
** formatter (so a bad %s argument is seen by ASan), BUG() as a test failure. */
#ifndef SAA_SHIM_H
#define SAA_SHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <errno.h>

#include "hegel_c.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint8_t  __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef uint64_t __u64;
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef uint64_t __le64;
typedef uint64_t dma_addr_t;
typedef uint64_t v4l2_std_id;
typedef long long loff_t;
typedef unsigned int gfp_t;

#define __iomem
#define __force
#define __user
#define __init
#define __exit

#ifndef offsetof
#define offsetof(t, m) __builtin_offsetof (t, m)
#endif
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))

/* --- little endian host (x86-64): conversions are the identity --- */
#define cpu_to_le16(x) ((__u16) (x))
#define cpu_to_le32(x) ((__u32) (x))
#define le16_to_cpu(x) ((__u16) (x))
#define le32_to_cpu(x) ((__u32) (x))

/* --- printk: formatted for real into a scratch buffer, then dropped --- */
#define KERN_ERR     ""
#define KERN_INFO    ""
#define KERN_DEBUG   ""
#define KERN_WARNING ""
#define KERN_CONT    ""
static inline int __attribute__ ((format (printf, 1, 2))) printk (const char * fmt, ...)
{
  char scratch[1024];
  va_list ap;
  va_start (ap, fmt);
  int n = vsnprintf (scratch, sizeof scratch, fmt, ap);
  va_end (ap);
  return n;
}
#define DUMP_PREFIX_OFFSET 1
#define print_hex_dump(lvl, pfx, type, rs, gs, buf, len, ascii) \
  do { (void) (buf); (void) (len); } while (0)

/* --- BUG / WARN: reaching one is a finding --- */
#define BUG() hegel_fail ("BUG() reached at " __FILE__ ":" HEGEL__STR (__LINE__))
#define BUG_ON(c) do { if (c) BUG (); } while (0)
#define WARN_ON(c) ({ int __w = !!(c); if (__w) hegel_fail ("WARN_ON at " __FILE__); __w; })

/* --- memory --- */
#define GFP_KERNEL 0u
static inline void * kzalloc (size_t n, gfp_t f) { (void) f; void * p = malloc (n); if (p) memset (p, 0, n); return p; }
static inline void * kmalloc (size_t n, gfp_t f) { (void) f; return malloc (n); }
static inline void kfree (const void * p) { free ((void *) p); }

/* --- MMIO is ordinary memory here --- */
static inline u32 readl (const volatile void * addr) { return *(const volatile u32 *) addr; }
static inline void writel (u32 v, volatile void * addr) { *(volatile u32 *) addr = v; }
/* byte loops, not memcpy: a zero-length copy from a NULL buffer is fine for
** the kernel's memcpy_toio but would trip UBSan's nonnull check on memcpy */
static inline void shim_io_copy (void * dst, const void * src, size_t n)
{
  volatile u8 * d = dst;
  const volatile u8 * s = src;
  for (size_t i = 0; i < n; i++)
    d[i] = s[i];
}
#define memcpy_toio(dst, src, n)   shim_io_copy ((void *) (dst), (const void *) (src), (n))
#define memcpy_fromio(dst, src, n) shim_io_copy ((void *) (dst), (const void *) (src), (n))

/* --- time: the simulated hardware may hook mdelay (bus_set's wait loop) --- */
extern void saa_shim_mdelay_hook (void);
#define mdelay(n) saa_shim_mdelay_hook ()
#define msleep(n) do { } while (0)
#define udelay(n) do { } while (0)

/* --- locks / waits / lists: single-threaded tests --- */
struct mutex { int dummy; };
#define mutex_init(m)   do { (void) (m); } while (0)
#define mutex_lock(m)   do { (void) (m); } while (0)
#define mutex_unlock(m) do { (void) (m); } while (0)
#define DEFINE_MUTEX(n) struct mutex n
typedef struct { int dummy; } wait_queue_head_t;
#define init_waitqueue_head(q) do { (void) (q); } while (0)
#define wake_up(q) do { (void) (q); } while (0)
typedef struct { int counter; } atomic_t;
struct list_head { struct list_head * next, * prev; };
struct work_struct { int dummy; };

/* --- opaque or placeholder kernel / media types used by saa7164.h --- */
struct file;
struct task_struct;
struct video_device;
struct dvb_frontend;
struct v4l2_input;
struct v4l2_tuner;
struct v4l2_frequency;
struct seq_file;
struct pci_dev { unsigned short subsystem_vendor, subsystem_device; };
struct v4l2_fh { int dummy; };
static inline struct v4l2_fh * file_to_v4l2_fh (struct file * f) { return (struct v4l2_fh *) f; }
struct v4l2_device { int dummy; };
struct v4l2_ctrl_handler { int dummy; };
struct dvb_adapter { int dummy; };
struct dvb_demux { int dummy; };
struct dmxdev { int dummy; };
struct dmx_frontend { int dummy; };
struct dvb_net { int dummy; };
struct i2c_adapter { void * algo_data; };
struct i2c_client { int dummy; };
struct tveeprom { u32 model; };
static inline void tveeprom_hauppauge_analog (struct tveeprom * tv, u8 * data)
{ tv->model = data[0] | (data[1] << 8); }

/* --- V4L2 constants api.c compares against (uapi values) --- */
#define V4L2_STD_PAL_B   ((v4l2_std_id) 0x00000001)
#define V4L2_STD_PAL_B1  ((v4l2_std_id) 0x00000002)
#define V4L2_STD_PAL_G   ((v4l2_std_id) 0x00000004)
#define V4L2_STD_PAL_H   ((v4l2_std_id) 0x00000008)
#define V4L2_STD_PAL_I   ((v4l2_std_id) 0x00000010)
#define V4L2_STD_PAL_D   ((v4l2_std_id) 0x00000020)
#define V4L2_STD_PAL_D1  ((v4l2_std_id) 0x00000040)
#define V4L2_STD_PAL_K   ((v4l2_std_id) 0x00000080)
#define V4L2_STD_PAL_M   ((v4l2_std_id) 0x00000100)
#define V4L2_STD_PAL_N   ((v4l2_std_id) 0x00000200)
#define V4L2_STD_PAL_Nc  ((v4l2_std_id) 0x00000400)
#define V4L2_STD_NTSC_M     ((v4l2_std_id) 0x00001000)
#define V4L2_STD_NTSC_M_JP  ((v4l2_std_id) 0x00002000)
#define V4L2_STD_NTSC_M_KR  ((v4l2_std_id) 0x00008000)
#define V4L2_STD_SECAM_L ((v4l2_std_id) 0x00400000)
#define V4L2_STD_NTSC   (V4L2_STD_NTSC_M | V4L2_STD_NTSC_M_JP | V4L2_STD_NTSC_M_KR)
#define V4L2_STD_PAL_DK (V4L2_STD_PAL_D | V4L2_STD_PAL_D1 | V4L2_STD_PAL_K)
#define V4L2_MPEG_STREAM_TYPE_MPEG2_PS   1
#define V4L2_MPEG_VIDEO_BITRATE_MODE_CBR 1
#define V4L2_MPEG_VIDEO_ASPECT_1x1     0
#define V4L2_MPEG_VIDEO_ASPECT_4x3     1
#define V4L2_MPEG_VIDEO_ASPECT_16x9    2
#define V4L2_MPEG_VIDEO_ASPECT_221x100 3

#endif /* SAA_SHIM_H */
