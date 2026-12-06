/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Brings in arch/x86/tools/insn_decoder_test.c (and through it the
** decoder) with main() renamed to insn_decoder_test_main and exit() caught
** by a longjmp, and gives insn_dt_run(): run that main on an in-memory
** stdin with -y / -n, capturing stdout and stderr.
** Include after hegel_c.h, and never in a file that also includes
** insn_sanity.c (both include the decoder). */
#ifndef INSN_DT_H
#define INSN_DT_H

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include <unistd.h>
#include "hegel_c.h"

static jmp_buf insn_dt_jmp;
static int insn_dt_code;

static void insn_dt_exit (int code) __attribute__ ((noreturn));

#define exit(c) insn_dt_exit (c)
#define main insn_decoder_test_main
#include <insn_decoder_test.c>
#undef main
#undef exit

static void insn_dt_exit (int code)
{
  insn_dt_code = code;
  longjmp (insn_dt_jmp, 1);
}

struct insn_dt_result {
  int exited;        /* main called exit() (usage / malformed line) */
  int code;          /* its status */
  int ret;           /* main's return value otherwise */
  char *out;         /* captured stdout (malloc'd, NUL-terminated) */
  size_t outlen;
  char *err;         /* captured stderr */
  size_t errlen;
};

/* input must be non-empty.  On success the caller frees r->out / r->err
** (insn_dt_free).  Returns 0 if the streams could not be set up. */
static int insn_dt_run (const char *input, size_t len, int mode64, struct insn_dt_result *r)
{
  char a0[] = "insn_decoder_test";
  char a1[] = "-n";
  char *argv[3];
  FILE *in, *out, *err;
  FILE *save_in = stdin, *save_out = stdout, *save_err = stderr;

  memset (r, 0, sizeof *r);
  in = fmemopen ((void *) input, len, "r");
  out = open_memstream (&r->out, &r->outlen);
  err = open_memstream (&r->err, &r->errlen);
  if (!in || !out || !err) {
    if (in)
      fclose (in);
    if (out)
      fclose (out);
    if (err)
      fclose (err);
    free (r->out);
    free (r->err);
    r->out = r->err = NULL;
    return 0;
  }
  if (mode64)
    a1[1] = 'y';
  argv[0] = a0;
  argv[1] = a1;
  argv[2] = NULL;
  optind = 1;

  stdin = in;
  stdout = out;
  stderr = err;
  if (setjmp (insn_dt_jmp) == 0) {
    r->ret = insn_decoder_test_main (2, argv);
  } else {
    r->exited = 1;
    r->code = insn_dt_code;
  }
  stdin = save_in;
  stdout = save_out;
  stderr = save_err;

  fclose (in);
  fclose (out);
  fclose (err);
  return 1;
}

static void insn_dt_free (struct insn_dt_result *r)
{
  free (r->out);
  free (r->err);
  r->out = r->err = NULL;
}

#endif
