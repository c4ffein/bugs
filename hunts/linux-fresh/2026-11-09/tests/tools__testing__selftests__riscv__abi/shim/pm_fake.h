/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Harness for tools/testing/selftests/riscv/abi/pointer_masking.c on a
** non-RISC-V host.
**
** The selftest's logic sits on prctl(PR_{SET,GET}_TAGGED_ADDR_CTRL), the
** abi.tagged_addr_disabled sysctl file, fork/wait/execve and real
** dereferences of tagged pointers.  This header includes every libc header
** the selftest and kselftest.h include, then redirects (function-like macros,
** so `format(printf, ..)` attributes are left alone):
**
**   prctl          -> fk_prctl: a model of the riscv kernel's
**                     set_tagged_addr_ctrl / get_tagged_addr_ctrl
**                     (arch/riscv/kernel/process.c), written from reading it,
**                     with optional mutations and fault injection
**   open/pwrite/close -> the sysctl file, backed by the model
**   fork/wait/execve  -> fork() always "returns in the parent"; wait reports
**                     the status a correct kernel gives (exit 42)
**   exit           -> longjmp back to the harness (kselftest's exit paths)
**   printf/vprintf -> discarded (TAP output)
**
** Functions that dereference tagged pointers (test_dereference*,
** test_tagged_addr_abi*, execve_child) are compiled but never called: on
** x86-64 those addresses are non-canonical and the result says nothing
** about RISC-V. */
#ifndef PM_FAKE_H
#define PM_FAKE_H

#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include "hegel_c.h"

#ifndef __riscv_xlen
#define __riscv_xlen 64
#endif

#define FK_SHIFT  24
#define FK_MASK   (0x7fUL << FK_SHIFT)
#define FK_ENABLE 1UL
#define FK_SYSCTL_PATH "/proc/sys/abi/tagged_addr_disabled"
#define FK_SYSCTL_FD 77

enum fk_mutation {
  FK_MUT_NONE = 0,
  FK_MUT_GET_ZERO_PMLEN,     /* GET reports PMLEN 0 although one is active */
  FK_MUT_GET_BAD_PMLEN,      /* GET reports 8 where 7 is active */
  FK_MUT_SET_REJECT_SMALL,   /* SET fails with EINVAL for requests 1..6 */
  FK_MUT_SET_ROUND_DOWN,     /* SET picks 7 for requests 8..16 when 7 exists */
  FK_MUT_SET_REJECT_ZERO,    /* SET fails with EINVAL for request 0 */
  FK_MUT_COUNT
};

struct fk_kernel {
  /* hardware / config */
  int supm;                 /* Supm extension present */
  int have7, have16;        /* envcfg.PMM WARL probing results */
  int sysctl_disabled;      /* abi.tagged_addr_disabled */
  int locked;               /* MM_CONTEXT_LOCK_PMLEN */
  int mutation;
  /* task state */
  int envcfg_pmlen;         /* effective PMLEN (envcfg.PMM) */
  int mm_pmlen;             /* mm->context.pmlen: nonzero iff ABI enabled */
  /* fault injection: prctl call #i fails with fail_errno when bit i is set */
  uint64_t prctl_fail_mask;
  int fail_errno;
  int open_fails, pwrite_fails;
  /* recorded */
  int n_prctl;
  int exited, exit_code;
};

static struct fk_kernel fk;
static jmp_buf fk_exit_jmp;

/* The model.  Returns 0 or a negative errno. */
static long fk_model_set (const struct fk_kernel *k, unsigned long arg, int *eff_out, int *mm_out)
{
  if (!k->supm) return -EINVAL;
  if (arg & ~(FK_MASK | FK_ENABLE)) return -EINVAL;
  int req = (int) ((arg & FK_MASK) >> FK_SHIFT);
  int eff;
  if (req == 0) eff = 0;
  else if (req <= 7 && k->have7) eff = 7;
  else if (req <= 16 && k->have16) eff = 16;
  else return -EINVAL;
  switch (k->mutation) {
  case FK_MUT_SET_REJECT_SMALL:
    if (req >= 1 && req <= 6) return -EINVAL;
    break;
  case FK_MUT_SET_ROUND_DOWN:
    if (req >= 8 && req <= 16 && k->have7) eff = 7;
    break;
  case FK_MUT_SET_REJECT_ZERO:
    if (req == 0) return -EINVAL;
    break;
  }
  if ((arg & FK_ENABLE) && (k->sysctl_disabled || !eff)) return -EINVAL;
  int mm = (arg & FK_ENABLE) ? eff : 0;
  if (k->locked && k->mm_pmlen != mm) return -EBUSY;
  *eff_out = eff;
  *mm_out = mm;
  return 0;
}

static long fk_model_get (const struct fk_kernel *k)
{
  if (!k->supm) return -EINVAL;
  int shown = k->envcfg_pmlen;
  if (k->mutation == FK_MUT_GET_ZERO_PMLEN) shown = 0;
  if (k->mutation == FK_MUT_GET_BAD_PMLEN && shown == 7) shown = 8;
  return ((long) shown << FK_SHIFT) | (k->mm_pmlen ? (long) FK_ENABLE : 0);
}

static int fk_prctl (int option, ...)
{
  va_list ap;
  va_start (ap, option);
  /* glibc's prctl() reads unsigned long too; the selftest passes int, so keep
  ** the low 32 bits only (the upper half of an int vararg slot is unspecified) */
  unsigned long arg2 = (unsigned int) va_arg (ap, unsigned long);
  va_end (ap);
  int idx = fk.n_prctl++;
  if (idx < 64 && (fk.prctl_fail_mask >> idx) & 1) {
    errno = fk.fail_errno;
    return -1;
  }
  long r;
  if (option == PR_SET_TAGGED_ADDR_CTRL) {
    int eff = 0, mm = 0;
    r = fk_model_set (&fk, arg2, &eff, &mm);
    if (r == 0) { fk.envcfg_pmlen = eff; fk.mm_pmlen = mm; }
  } else if (option == PR_GET_TAGGED_ADDR_CTRL) {
    r = fk_model_get (&fk);
  } else {
    r = -EINVAL;
  }
  if (r < 0) { errno = (int) -r; return -1; }
  return (int) r;
}

static int fk_open (const char *path, int flags, ...)
{
  (void) flags;
  if (strcmp (path, FK_SYSCTL_PATH) != 0 || fk.open_fails) { errno = ENOENT; return -1; }
  return FK_SYSCTL_FD;
}

static ssize_t fk_pwrite (int fd, const void *buf, size_t count, off_t off)
{
  (void) off;
  if (fd != FK_SYSCTL_FD) { errno = EBADF; return -1; }
  if (fk.pwrite_fails) { errno = EIO; return -1; }
  if (count >= 1) {
    char c = ((const char *) buf)[0];
    if (c == '0') fk.sysctl_disabled = 0;
    else if (c == '1') fk.sysctl_disabled = 1;
    else { errno = EINVAL; return -1; }
  }
  return (ssize_t) count;
}

static int fk_close (int fd)
{
  return fd == FK_SYSCTL_FD ? 0 : (errno = EBADF, -1);
}

static pid_t fk_fork (void) { return 1; }

static pid_t fk_wait (int *status)
{
  if (status) *status = 42 << 8;   /* WIFEXITED, WEXITSTATUS == 42 */
  return 1;
}

static int fk_execve (const char *p, char *const a[], char *const e[])
{
  errno = ENOSYS;
  return -1;
}

static void __attribute__ ((noreturn)) fk_exit (int code)
{
  fk.exited = 1;
  fk.exit_code = code;
  longjmp (fk_exit_jmp, 1);
}

static int fk_printf (const char *fmt, ...) { (void) fmt; return 0; }
static int fk_vprintf (const char *fmt, va_list ap) { (void) fmt; (void) ap; return 0; }

#define prctl(...)       fk_prctl (__VA_ARGS__)
#define open(...)        fk_open (__VA_ARGS__)
#define pwrite(...)      fk_pwrite (__VA_ARGS__)
#define close(...)       fk_close (__VA_ARGS__)
#define fork()           fk_fork ()
#define wait(...)        fk_wait (__VA_ARGS__)
/* variadic: the selftest passes a brace-enclosed compound literal */
#define execve(...)      fk_execve (__VA_ARGS__)
#define exit(...)        fk_exit (__VA_ARGS__)
#define printf(...)      fk_printf (__VA_ARGS__)
#define vprintf(...)     fk_vprintf (__VA_ARGS__)
#define main             pointer_masking_main

/* Run fn under the harness; returns 1 if it left through kselftest's exit(). */
static int fk_run (void (*fn) (void))
{
  if (setjmp (fk_exit_jmp))
    return 1;
  fn ();
  return 0;
}

/* Fresh kernel + kselftest state; call after including the selftest. */
#define FK_RESET()                                   \
  do {                                               \
    memset (&fk, 0, sizeof fk);                      \
    ksft_reset_state ();                             \
    min_pmlen = 0;                                   \
    max_pmlen = 0;                                   \
  } while (0)

#endif /* PM_FAKE_H */
