/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* kcvs.h — the kernel primitives the reproduced drivers/media/i2c/cvs
** helpers need in userspace: fixed-width and big-endian types, kmalloc/kfree
** with the __free(kfree) cleanup attribute, WARN_ON_ONCE as a counter the
** test can read, ARRAY_SIZE / BIT / GENMASK, and a fake I2C master whose
** send/recv the test drives (a model of the device: a recv buffer, a
** programmable short count, and a log of what was sent). */
#ifndef KCVS_H
#define KCVS_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef uint16_t __be16;   /* storage; conversion is explicit below */
typedef unsigned int gfp_t;

#define GFP_KERNEL 0u
#define BIT(n)        (1UL << (n))
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (sizeof(long) * 8 - 1 - (h))))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define __packed      __attribute__((packed))

/* big-endian 16-bit, byte-order explicit (host may be LE or BE) */
static inline __be16 cpu_to_be16 (u16 v) { return (__be16) (((v & 0xff) << 8) | (v >> 8)); }
static inline u16    be16_to_cpu (__be16 v) { return (u16) (((v & 0xff) << 8) | (v >> 8)); }

/* WARN_ON_ONCE: count, never abort (the helper's own return path handles it). */
static int kcvs_warns;
#define WARN_ON_ONCE(cond) ({ int __w = !!(cond); if (__w) kcvs_warns++; __w; })

/* allocation with the scope-based cleanup the driver uses */
static inline void *kmalloc (size_t n, gfp_t gfp) { (void) gfp; return malloc (n ? n : 1); }
static inline void kfree (const void *p) { free ((void *) p); }
static inline void __free_kfree (void *p) { kfree (*(void **) p); }
#define __free(func) __attribute__((__cleanup__(__free_##func)))

/* dev_dbg / dev_info: compiled (args type-checked) but silent */
#define dev_dbg(d, fmt, ...)  do { (void) (d); if (0) printf (fmt, ##__VA_ARGS__); } while (0)
#define dev_info(d, fmt, ...) do { (void) (d); if (0) printf (fmt, ##__VA_ARGS__); } while (0)

/* ---- fake I2C master: the device model the test programs ---- */
#define KCVS_DEV_BUF 1024
struct kcvs_i2c {
  /* recv side: bytes the device will return, and a cap on how many */
  u8   recv_buf[KCVS_DEV_BUF];
  int  recv_avail;    /* bytes available to hand back */
  int  recv_force;    /* >=0: return this count instead of the requested size */
  int  recv_err;      /* <0: return this errno */
  /* send side: a log of the last send */
  u8   send_buf[KCVS_DEV_BUF];
  int  send_len;      /* bytes of the last send */
  int  send_force;    /* >=0: claim this many were sent */
  int  send_err;      /* <0: return this errno */
};
struct i2c_client { struct kcvs_i2c *model; };

static inline int i2c_master_send (struct i2c_client *c, const char *buf, int count)
{
  struct kcvs_i2c *m = c->model;
  if (m->send_err < 0)
    return m->send_err;
  if (count > KCVS_DEV_BUF)
    count = KCVS_DEV_BUF;
  memcpy (m->send_buf, buf, count);
  m->send_len = count;
  return m->send_force >= 0 ? m->send_force : count;
}
static inline int i2c_master_recv (struct i2c_client *c, char *buf, int count)
{
  struct kcvs_i2c *m = c->model;
  int n;
  if (m->recv_err < 0)
    return m->recv_err;
  n = count < m->recv_avail ? count : m->recv_avail;
  memcpy (buf, m->recv_buf, n);          /* only the available bytes are defined */
  return m->recv_force >= 0 ? m->recv_force : count;
}

#endif /* KCVS_H */
