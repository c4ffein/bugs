/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for tools/testing/selftests/net/tcp_ao/lib (H30, fresh hunt
** 2026-11-09).  Each test #includes one or more of the library's .c files
** (found through -iquote $(AOLIB)) after this header, which provides what
** lib/setup.c and lib/kconfig.c would: the __test_* message sinks (captured
** into ao_msgs so tests can check what was printed), test_failed,
** test_add_destructor and kernel_config_has (every feature present).
**
** exit() inside the library (test_error) is redirected to ao_exit, which
** longjmps back to the test when AO_TRY armed it: a malformed input the
** library reports through test_error is an acceptable outcome, an
** overflow or crash is not. */
#ifndef AO_HARNESS_H
#define AO_HARNESS_H

#include "hegel_c.h"

/* every system header the library files include, before the exit macro */
#include <arpa/inet.h>
#include <errno.h>
#include <inttypes.h>
#include <netinet/in.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <unistd.h>
#include <linux/snmp.h>
#include <linux/tcp.h>

static jmp_buf ao_jmp;
static int ao_jmp_armed;
static int ao_exit_code;

__attribute__ ((noreturn)) static void ao_exit (int code)
{
  ao_exit_code = code;
  if (ao_jmp_armed) {
    ao_jmp_armed = 0;
    longjmp (ao_jmp, 1);
  }
  hegel_fail ("library called exit() outside an armed AO_TRY");
  abort ();
}
#define exit(code) ao_exit (code)

/* AO_TRY { call } else { exited through test_error } */
#define AO_TRY if ((ao_jmp_armed = 1, setjmp (ao_jmp) == 0))
#define AO_DISARM() (ao_jmp_armed = 0)

static char ao_msgs[1 << 16];
static size_t ao_msgs_len;
static int ao_failed;

static void ao_msg_append (const char *kind, const char *buf)
{
  int n = snprintf (ao_msgs + ao_msgs_len, sizeof ao_msgs - ao_msgs_len, "%s%s", kind, buf);
  if (n > 0) {
    ao_msgs_len += (size_t) n;
    if (ao_msgs_len >= sizeof ao_msgs)
      ao_msgs_len = sizeof ao_msgs - 1;
  }
}

static void ao_msgs_reset (void)
{
  ao_msgs_len = 0;
  ao_msgs[0] = '\0';
}

void __test_msg (const char *buf) { ao_msg_append ("# ", buf); }
void __test_ok (const char *buf) { ao_msg_append ("ok ", buf); }
void __test_fail (const char *buf) { ao_msg_append ("not ok ", buf); }
void __test_xfail (const char *buf) { ao_msg_append ("xfail ", buf); }
void __test_error (const char *buf) { ao_msg_append ("error ", buf); }
void __test_skip (const char *buf) { ao_msg_append ("skip ", buf); }
void test_failed (void) { ao_failed++; }
void test_add_destructor (void (*d) (void)) { (void) d; }

/* Place after including the library: lib/kconfig.c's probe, all present. */
#define AO_KCONFIG_ALL_PRESENT \
  bool kernel_config_has (enum test_needs_kconfig k) { (void) k; return true; }

/* Fill the stack below the caller with one byte value, so that locals of
** the next call that are read before being written see a known, valid
** looking value instead of whatever was there. */
__attribute__ ((noinline)) static void ao_paint_stack (unsigned char byte)
{
  volatile unsigned char buf[16384];
  for (size_t i = 0; i < sizeof buf; i++)
    buf[i] = byte;
}

#endif
