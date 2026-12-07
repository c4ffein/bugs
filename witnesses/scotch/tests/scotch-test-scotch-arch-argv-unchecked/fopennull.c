/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  LD_PRELOAD shim: end the program with exit code FOPENNULLEXIT when
**  fopen() is given a null file name.  The C library of this system
**  answers such a call with a null stream and EFAULT, others crash in
**  it; the call is undefined behavior in both cases, and this shim makes
**  it visible in the same way everywhere.  All other calls go to the C
**  library.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>

#define FOPENNULLEXIT               99

static
FILE *
fopenNext (
const char *        funcnam,
const char *        pathptr,
const char *        modeptr)
{
  FILE *              (* funcptr) (const char *, const char *);

  if (pathptr == NULL) {
    static const char   mesgtab[] = "fopennull: fopen() called with a null file name\n";

    if (write (2, mesgtab, sizeof (mesgtab) - 1) < 0) {} /* No stream may be usable here */
    _exit (FOPENNULLEXIT);
  }

  funcptr = (FILE * (*) (const char *, const char *)) dlsym (RTLD_NEXT, funcnam);
  return ((funcptr != NULL) ? funcptr (pathptr, modeptr) : NULL);
}

FILE *
fopen (
const char *        pathptr,
const char *        modeptr)
{
  return (fopenNext ("fopen", pathptr, modeptr));
}

FILE *
fopen64 (
const char *        pathptr,
const char *        modeptr)
{
  return (fopenNext ("fopen64", pathptr, modeptr));
}
