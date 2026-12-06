/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Minimal userspace stand-ins for the kernel headers that
** drivers/iio/common/scmi_sensors/scmi_iio.c and include/linux/scmi_protocol.h
** pull in.  Every shim/linux/... header just includes this file.  Written for
** this harness (not copied): only the names the driver uses, with the
** semantics the kernel documents.  The real include/linux/scmi_protocol.h
** and include/linux/device-id/scmi.h are reached through -idirafter. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/types.h>

#include "hegel_c.h"

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef long long s64;
typedef uint8_t  __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef unsigned long long __u64;
typedef s64 ktime_t;
typedef unsigned int gfp_t;

/* ---- compiler / module noise ---- */
#define __must_check
#define __init
#define __exit
#define __iomem
#define __printf(a, b)
#define IS_REACHABLE(x) 0
#define IS_ENABLED(x) 0
#define THIS_MODULE ((struct module *)0)
#define KBUILD_MODNAME "scmi_iio"
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define MODULE_DEVICE_TABLE(type, name)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
/* module_scmi_driver() expands to module_driver(): register nothing. */
#define module_driver(...)

struct module;
struct device { int shim_unused; };
struct device_driver { const char *name; };

#ifndef container_of
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))
#endif
#define container_of_const(ptr, type, member) container_of(ptr, type, member)

/* ---- bits / bitfield ---- */
#define BIT(nr)              (1UL << (nr))
#define GENMASK(h, l)        (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (63 - (h))))
#define __bf_shf(x)          (__builtin_ctzll ((unsigned long long)(x)))
/* FIELD_PREP: cast to the mask's type, shift into place, mask (runtime part of
** include/linux/bitfield.h; its checks are compile-time only). */
#define FIELD_PREP(mask, val) \
  ((__typeof__ (mask))(((__typeof__ (mask))(val) << __bf_shf (mask)) & (mask)))
#define FIELD_GET(mask, reg) \
  ((__typeof__ (mask))(((reg) & (mask)) >> __bf_shf (mask)))
#define lower_32_bits(n)     ((u32)((n) & 0xffffffff))
#define upper_32_bits(n)     ((u32)(((n) >> 16) >> 16))

/* ---- math ---- */
/* do_div: the 64-bit semantics of include/asm-generic/div64.h, as its
** kernel-doc states them: the DIVISOR IS A uint32_t, n is updated in place,
** the remainder is returned. */
#define do_div(n, base) ({                         \
    uint32_t __base = (base);                       \
    uint32_t __rem;                                 \
    __rem = ((uint64_t)(n)) % __base;               \
    (n) = ((uint64_t)(n)) / __base;                 \
    __rem;                                          \
  })
u64 int_pow (u64 base, unsigned int exp);   /* lib/math/int_pow.c, #included */

static inline size_t array_size (size_t a, size_t b)
{
  size_t r;
  if (__builtin_mul_overflow (a, b, &r)) return SIZE_MAX;
  return r;
}

/* ---- time / units ---- */
#define NSEC_PER_SEC   1000000000L
#define MICROHZ_PER_HZ 1000000UL
static inline s64 ktime_to_ns (ktime_t kt) { return kt; }

/* ---- errors ---- */
#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void *)(x) >= (unsigned long)-MAX_ERRNO)
static inline void *ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void *ptr) { return (long) ptr; }
static inline bool IS_ERR (const void *ptr) { return IS_ERR_VALUE ((unsigned long) ptr); }

/* ---- printk ---- */
#define dev_err(dev, ...)  do { (void)(dev); } while (0)
#define dev_warn(dev, ...) do { (void)(dev); } while (0)
#define dev_dbg(dev, ...)  do { (void)(dev); } while (0)
#define dev_err_probe(dev, err, ...) ({ (void)(dev); (int)(err); })
#define dev_err_ptr_probe(dev, err, ...) ERR_PTR (dev_err_probe (dev, err, __VA_ARGS__))

static inline int scnprintf (char *buf, size_t size, const char *fmt, ...)
{
  va_list ap;
  int i;
  if (size == 0) return 0;
  va_start (ap, fmt);
  i = vsnprintf (buf, size, fmt, ap);
  va_end (ap);
  if (i < 0) return 0;
  return ((size_t) i >= size) ? (int)(size - 1) : i;
}

#define KSHIM_PAGE_SIZE 4096
static inline int sysfs_emit (char *buf, const char *fmt, ...)
{
  va_list ap;
  int i;
  va_start (ap, fmt);
  i = vsnprintf (buf, KSHIM_PAGE_SIZE, fmt, ap);
  va_end (ap);
  return i;
}

/* ---- locks ---- */
struct mutex { int shim_unused; };
#define mutex_init(m)   do { (void)(m); } while (0)
#define mutex_lock(m)   do { (void)(m); } while (0)
#define mutex_unlock(m) do { (void)(m); } while (0)

/* ---- notifier ---- */
#define NOTIFY_DONE 0x0000
#define NOTIFY_OK   0x0001
struct notifier_block {
  int (*notifier_call) (struct notifier_block *nb, unsigned long action, void *data);
  struct notifier_block *next;
  int priority;
};

/* ---- devres: case-owned memory (hegel_alloc) when a test case is set ---- */
static hegel_testcase *kshim_tc;
static inline void *kshim_zalloc (size_t n)
{
  if (n == SIZE_MAX) return NULL;
  if (kshim_tc) return hegel_alloc (kshim_tc, n ? n : 1);
  return calloc (1, n ? n : 1);
}
#define devm_kzalloc(dev, size, gfp) kshim_zalloc (size)
#define devm_kzalloc_objs(dev, P, count, ...) \
  ((__typeof__ (P) *) kshim_zalloc (array_size ((count), sizeof (P))))

/* ---- IIO ---- */
enum iio_chan_type { IIO_VOLTAGE, IIO_ACCEL, IIO_ANGL_VEL, IIO_TIMESTAMP };
enum iio_modifier  { IIO_NO_MOD, IIO_MOD_X, IIO_MOD_Y, IIO_MOD_Z };
enum iio_endian    { IIO_CPU, IIO_BE, IIO_LE };
enum iio_shared_by { IIO_SEPARATE, IIO_SHARED_BY_TYPE, IIO_SHARED_BY_DIR, IIO_SHARED_BY_ALL };
enum iio_chan_info_enum {
  IIO_CHAN_INFO_RAW = 0,
  IIO_CHAN_INFO_PROCESSED,
  IIO_CHAN_INFO_SCALE,
  IIO_CHAN_INFO_OFFSET,
  IIO_CHAN_INFO_SAMP_FREQ = 12,
};
enum iio_available_type { IIO_AVAIL_LIST, IIO_AVAIL_RANGE };

#define IIO_VAL_INT            1
#define IIO_VAL_INT_PLUS_MICRO 2
#define IIO_VAL_INT_64         6
#define IIO_VAL_FRACTIONAL     10
#define INDIO_DIRECT_MODE      0x01

struct iio_dev;
struct iio_chan_spec;

struct iio_chan_spec_ext_info {
  const char *name;
  enum iio_shared_by shared;
  ssize_t (*read) (struct iio_dev *, uintptr_t private,
                   struct iio_chan_spec const *, char *buf);
  ssize_t (*write) (struct iio_dev *, uintptr_t private,
                    struct iio_chan_spec const *, const char *buf, size_t len);
  uintptr_t private;
};

struct iio_scan_type {
  char sign;
  u8 realbits;
  u8 storagebits;
  u8 shift;
  u8 repeat;
  enum iio_endian endianness;
};

struct iio_chan_spec {
  enum iio_chan_type type;
  int channel;
  int channel2;
  unsigned long address;
  int scan_index;
  struct iio_scan_type scan_type;
  long info_mask_separate;
  long info_mask_separate_available;
  long info_mask_shared_by_type;
  long info_mask_shared_by_type_available;
  const struct iio_chan_spec_ext_info *ext_info;
  unsigned modified:1;
  unsigned indexed:1;
};

#define IIO_CHAN_SOFT_TIMESTAMP(_si) (struct iio_chan_spec) { \
    .type = IIO_TIMESTAMP, .channel = -1, .scan_index = _si,   \
    .scan_type = { .sign = 's', .realbits = 64, .storagebits = 64 } }

struct iio_info {
  int (*read_raw) (struct iio_dev *, struct iio_chan_spec const *, int *val, int *val2,
                   long mask);
  int (*read_avail) (struct iio_dev *, struct iio_chan_spec const *, const int **vals,
                     int *type, int *length, long mask);
  int (*write_raw) (struct iio_dev *, struct iio_chan_spec const *, int val, int val2,
                    long mask);
};

struct iio_buffer_setup_ops {
  int (*preenable) (struct iio_dev *);
  int (*postenable) (struct iio_dev *);
  int (*predisable) (struct iio_dev *);
  int (*postdisable) (struct iio_dev *);
};

struct iio_dev {
  int modes;
  struct device dev;
  const char *name;
  const struct iio_info *info;
  const struct iio_chan_spec *channels;
  int num_channels;
  bool shim_buffer_enabled;
  void *shim_priv;
};

static inline void *iio_priv (const struct iio_dev *indio_dev)
{
  return indio_dev->shim_priv;
}

static inline struct iio_dev *devm_iio_device_alloc (struct device *parent, int sizeof_priv)
{
  size_t head = (sizeof (struct iio_dev) + 63) & ~(size_t) 63;
  char *p = kshim_zalloc (head + (size_t) sizeof_priv);
  struct iio_dev *d = (struct iio_dev *) p;
  if (!p) return NULL;
  d->shim_priv = p + head;
  return d;
}

static inline bool iio_device_claim_direct (struct iio_dev *indio_dev)
{
  return !indio_dev->shim_buffer_enabled;
}
#define iio_device_release_direct(indio_dev) do { (void)(indio_dev); } while (0)

/* What the driver pushed last: the harness checks it. */
static s64 kshim_pushed_data[4];
static s64 kshim_pushed_ts;
static int kshim_push_count;
static inline int iio_push_to_buffers_with_timestamp (struct iio_dev *indio_dev,
                                                      void *data, int64_t timestamp)
{
  (void) indio_dev;
  memcpy (kshim_pushed_data, data, sizeof (kshim_pushed_data));
  kshim_pushed_ts = timestamp;
  kshim_push_count++;
  return 0;
}

static inline int devm_iio_kfifo_buffer_setup (struct device *dev, struct iio_dev *indio_dev,
                                               const struct iio_buffer_setup_ops *ops)
{
  (void) dev; (void) indio_dev; (void) ops;
  return 0;
}
static inline int devm_iio_device_register (struct device *dev, struct iio_dev *indio_dev)
{
  (void) dev; (void) indio_dev;
  return 0;
}

#endif /* KSHIM_H */
