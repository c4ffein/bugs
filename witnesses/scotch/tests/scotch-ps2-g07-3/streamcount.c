/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Preloaded library that counts the C streams of the process: every
**  successful fopen() or fdopen() adds one, every fclose() takes one off.
**  streamCountOpen() returns the number of streams that are open.  The C
**  library keeps a stream that is never closed in its own list, so that a
**  leak checker does not see it.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>

static int          streamnbr = 0;

static
void *
streamNext (
const char * const  nameptr)
{
  return (dlsym (RTLD_NEXT, nameptr));
}

FILE *
fopen (
const char *        pathptr,
const char *        modeptr)
{
  static FILE *     (* funcptr) (const char *, const char *) = NULL;
  FILE *              fileptr;

  if (funcptr == NULL)
    funcptr = (FILE * (*) (const char *, const char *)) streamNext ("fopen");
  if ((fileptr = funcptr (pathptr, modeptr)) != NULL)
    __sync_fetch_and_add (&streamnbr, 1);
  return (fileptr);
}

FILE *
fopen64 (
const char *        pathptr,
const char *        modeptr)
{
  static FILE *     (* funcptr) (const char *, const char *) = NULL;
  FILE *              fileptr;

  if (funcptr == NULL)
    funcptr = (FILE * (*) (const char *, const char *)) streamNext ("fopen64");
  if ((fileptr = funcptr (pathptr, modeptr)) != NULL)
    __sync_fetch_and_add (&streamnbr, 1);
  return (fileptr);
}

FILE *
fdopen (
int                 filenum,
const char *        modeptr)
{
  static FILE *     (* funcptr) (int, const char *) = NULL;
  FILE *              fileptr;

  if (funcptr == NULL)
    funcptr = (FILE * (*) (int, const char *)) streamNext ("fdopen");
  if ((fileptr = funcptr (filenum, modeptr)) != NULL)
    __sync_fetch_and_add (&streamnbr, 1);
  return (fileptr);
}

int
fclose (
FILE *              fileptr)
{
  static int        (* funcptr) (FILE *) = NULL;

  if (funcptr == NULL)
    funcptr = (int (*) (FILE *)) streamNext ("fclose");
  __sync_fetch_and_sub (&streamnbr, 1);
  return (funcptr (fileptr));
}

int
streamCountOpen (void)
{
  return (__sync_fetch_and_add (&streamnbr, 0));
}
