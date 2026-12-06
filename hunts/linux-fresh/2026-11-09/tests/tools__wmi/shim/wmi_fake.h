/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Fake sysfs / devfs for tools/wmi/dell-smbios-example.c.
**
** The example is a userspace program; every external effect goes through
** fopen / open / ioctl / close / printf.  This header includes the libc
** headers the example includes (so its own #includes become no-ops), then
** redirects those calls to an in-memory model before the example's .c is
** #included by the test file:
**
**   #define WMI_SAFE_SPRINTF   (optional: truncate instead of overflowing,
**                               so tests of later logic aren't stopped by the
**                               path-buffer finding; see test_find_token_path_fits.c)
**   #include "wmi_fake.h"
**   #include "dell-smbios-example.c"   (from $(KERNEL)/tools/wmi on -I)
**
** The example's main() is renamed dell_example_main. */
#ifndef WMI_FAKE_H
#define WMI_FAKE_H

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "hegel_c.h"

#ifndef __packed
#define __packed __attribute__((packed))
#endif
#include <linux/wmi.h>

#define FAKE_DEVFS      "/dev/wmi/dell-smbios"
#define FAKE_TOKENS_DIR "/sys/bus/platform/devices/dell-smbios.0/tokens/"
#define FAKE_MAX_TOKENS 8
#define FAKE_FD         42

struct fake_file {
  int present;
  const char *data;
  size_t len;
};

struct fake_token {
  int used;
  uint16_t token;
  struct fake_file value;
  struct fake_file location;
};

struct fake_state {
  struct fake_token tok[FAKE_MAX_TOKENS];
  struct fake_file dev;          /* what fopen(FAKE_DEVFS) reads: the u64 buffer size */
  int dev_open_fails;            /* open(FAKE_DEVFS) fails */
  int ioctl_ret;                 /* 0 = success, else ioctl returns -1 */
  uint32_t out[4];               /* written to buffer->std.output on success */
  uint64_t req_size;             /* nonzero: emulate the driver's length check + full copy */
  /* nonzero: a stateful firmware model answers instead of out[] */
  int (*firmware) (struct dell_wmi_smbios_buffer *b);
  /* recorded */
  int n_ioctl;
  unsigned long last_req;
  uint16_t last_class, last_select;
  uint32_t last_in[4];
  uint64_t last_length;
  int n_fopen_dev, n_fopen_tok;
  int n_sprintf_overflow;        /* WMI_SAFE_SPRINTF: outputs that did not fit */
};

static struct fake_state fake;

static void fake_reset (void)
{
  memset (&fake, 0, sizeof fake);
}

static struct fake_token *fake_add_token (uint16_t token)
{
  for (int i = 0; i < FAKE_MAX_TOKENS; i++) {
    if (!fake.tok[i].used) {
      fake.tok[i].used = 1;
      fake.tok[i].token = token;
      return &fake.tok[i];
    }
  }
  hegel_health_fail ("fake: too many tokens");
  return NULL;
}

static void fake_set_file (struct fake_file *f, const char *data, size_t len)
{
  f->present = 1;
  f->data = data;
  f->len = len;
}

static FILE *fake_stream (const struct fake_file *f)
{
  FILE *s = tmpfile ();
  if (!s) {
    hegel_health_fail ("fake: tmpfile failed");
    return NULL;
  }
  if (f->len)
    fwrite (f->data, 1, f->len, s);
  rewind (s);
  return s;
}

static int fake_hex4 (const char *p, uint16_t *out)
{
  unsigned v = 0;
  for (int i = 0; i < 4; i++) {
    char c = p[i];
    unsigned d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else return 0;
    v = v * 16 + d;
  }
  *out = (uint16_t) v;
  return 1;
}

/* Paths may arrive truncated (WMI_SAFE_SPRINTF), so match "<dir><hex4>_v" /
** "<dir><hex4>_l" by prefix. */
static FILE *fake_fopen (const char *path, const char *mode)
{
  (void) mode;
  if (strcmp (path, FAKE_DEVFS) == 0) {
    fake.n_fopen_dev++;
    if (!fake.dev.present) { errno = ENOENT; return NULL; }
    return fake_stream (&fake.dev);
  }
  size_t dl = strlen (FAKE_TOKENS_DIR);
  uint16_t token;
  if (strncmp (path, FAKE_TOKENS_DIR, dl) == 0 && strlen (path) >= dl + 6
      && fake_hex4 (path + dl, &token) && path[dl + 4] == '_') {
    char kind = path[dl + 5];
    fake.n_fopen_tok++;
    for (int i = 0; i < FAKE_MAX_TOKENS; i++) {
      struct fake_token *t = &fake.tok[i];
      if (!t->used || t->token != token) continue;
      struct fake_file *f = kind == 'v' ? &t->value : kind == 'l' ? &t->location : NULL;
      if (f && f->present) return fake_stream (f);
    }
  }
  errno = ENOENT;
  return NULL;
}

static int fake_open (const char *path, int flags, ...)
{
  (void) flags;
  if (strcmp (path, FAKE_DEVFS) != 0 || fake.dev_open_fails) {
    errno = ENOENT;
    return -1;
  }
  return FAKE_FD;
}

static int fake_close (int fd)
{
  if (fd != FAKE_FD) { errno = EBADF; return -1; }
  return 0;
}

static int fake_ioctl (int fd, unsigned long req, void *arg)
{
  if (fd != FAKE_FD) { errno = EBADF; return -1; }
  struct dell_wmi_smbios_buffer *b = arg;
  fake.n_ioctl++;
  fake.last_req = req;
  fake.last_length = b->length;
  fake.last_class = b->std.cmd_class;
  fake.last_select = b->std.cmd_select;
  for (int i = 0; i < 4; i++) fake.last_in[i] = b->std.input[i];
  if (fake.ioctl_ret) { errno = EIO; return -1; }
  if (fake.req_size) {
    /* dell-smbios-wmi.c: length must equal req_buf_size, then the driver
    ** copies req_buf_size bytes in and back out. */
    static unsigned char scratch[1 << 16];
    if (b->length != fake.req_size || fake.req_size > sizeof scratch) {
      errno = EINVAL;
      return -1;
    }
    memcpy (scratch, b, fake.req_size);
    memcpy (b, scratch, fake.req_size);
  }
  if (fake.firmware)
    return fake.firmware (b);
  for (int i = 0; i < 4; i++) b->std.output[i] = fake.out[i];
  return 0;
}

static int fake_printf (const char *fmt, ...)
{
  (void) fmt;
  return 0;
}

#ifdef WMI_SAFE_SPRINTF
/* Bounded stand-in: writes at most the destination's size (known to the
** compiler for the example's local arrays) and records whether it fit. */
static int fake_sprintf_sized (char *dst, size_t cap, const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  int n = vsnprintf (dst, cap == (size_t) -1 ? 4096 : cap, fmt, ap);
  va_end (ap);
  if (n >= 0 && cap != (size_t) -1 && (size_t) n + 1 > cap)
    fake.n_sprintf_overflow++;
  return n;
}
#define sprintf(d, ...) fake_sprintf_sized ((d), __builtin_object_size ((d), 1), __VA_ARGS__)
#else
/* Checking stand-in: fails the test case before writing if the output and
** its NUL would not fit the destination. */
static int fake_sprintf_checked (char *dst, size_t cap, const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  int n = vsnprintf (NULL, 0, fmt, ap);
  va_end (ap);
  if (cap != (size_t) -1)
    HEGEL_ASSERT (n >= 0 && (size_t) n + 1 <= cap,
                  "sprintf needs %d bytes (with NUL) but destination holds %zu", n + 1, cap);
  va_start (ap, fmt);
  n = vsprintf (dst, fmt, ap);
  va_end (ap);
  return n;
}
#define sprintf(d, ...) fake_sprintf_checked ((d), __builtin_object_size ((d), 1), __VA_ARGS__)
#endif

#define fopen  fake_fopen
#define open   fake_open
#define close  fake_close
#define ioctl  fake_ioctl
#define printf fake_printf
#define main   dell_example_main

#endif /* WMI_FAKE_H */
