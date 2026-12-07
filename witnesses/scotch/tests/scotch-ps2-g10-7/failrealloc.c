/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  LD_PRELOAD shim that makes one call to realloc() fail.
**
**  FAIL_REALLOC_IN  : name of the library routine from which the call
**                     to fail is made.  The symbol of the routine may
**                     carry a prefix, such as "_SCOTCH".
**  FAIL_REALLOC_NTH : rank of the call to fail among the calls made
**                     from that routine (1 by default).
**
**  The calling routine is found from the return address, by dladdr(),
**  so that no allocation index has to be kept in step with the library.
**  The shim says on the standard error stream when it makes a call
**  fail, and prints the call stack if the program then crashes.  When
**  the program ends with success although no call was made to fail,
**  the shim ends it with status 77: the test could not run.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void *            (* reallocptr) (void *, size_t) = NULL;
static const char *         funcname = NULL;      /* Name of routine in which to fail    */
static long                 failnth  = 1;         /* Rank of call to fail                */
static long                 callnbr  = 0;         /* Number of calls made from routine   */
static int                  failflag = 0;         /* Set once a call was made to fail    */
static __thread int         nestflag = 0;         /* Set while the shim itself is at work */

static
void
failreallocExit (
int                 statval,
void *              dataptr)
{
  static const char   mesgtab[] = "failrealloc: the call to realloc() to make fail was never made\n";

  if ((funcname != NULL) && (failflag == 0) && (statval == 0)) {
    fflush (NULL);
    if (write (2, mesgtab, sizeof (mesgtab) - 1) < 0) {}
    _exit  (77);
  }
}

static
void
failreallocCrash (
int                 signval)
{
  static const char   mesgtab[] = "failrealloc: the program crashed, from:\n";
  void *              backtab[32];

  if (write (2, mesgtab, sizeof (mesgtab) - 1) < 0) {}
  backtrace_symbols_fd (backtab, backtrace (backtab, 32), 2);
  signal (signval, SIG_DFL);                      /* Let the program die of its signal */
  raise  (signval);
}

static
void __attribute__ ((constructor))
failreallocInit (void)
{
  const char *        nthptr;

  funcname = getenv ("FAIL_REALLOC_IN");
  if ((nthptr = getenv ("FAIL_REALLOC_NTH")) != NULL)
    failnth = atol (nthptr);
  on_exit (failreallocExit, NULL);
  if (funcname != NULL) {
    signal (SIGSEGV, failreallocCrash);
    signal (SIGBUS,  failreallocCrash);
  }
}

void *
realloc (
void *              oldptr,
size_t              newsiz)
{
  if (reallocptr == NULL)
    reallocptr = (void * (*) (void *, size_t)) dlsym (RTLD_NEXT, "realloc");

  if ((funcname != NULL) && (nestflag == 0)) {
    Dl_info             infodat;

    nestflag = 1;
    if ((dladdr (__builtin_return_address (0), &infodat) != 0) &&
        (infodat.dli_sname != NULL)) {
      size_t              symblen;
      size_t              funclen;

      symblen = strlen (infodat.dli_sname);
      funclen = strlen (funcname);
      if ((symblen >= funclen) &&
          (strcmp (infodat.dli_sname + symblen - funclen, funcname) == 0) &&
          (__sync_add_and_fetch (&callnbr, 1) == failnth)) {
        char                mesgtab[256];
        int                 mesglen;

        failflag = 1;
        mesglen  = snprintf (mesgtab, sizeof (mesgtab), "failrealloc: realloc() called from %s fails\n", infodat.dli_sname);
        if (write (2, mesgtab, mesglen) < 0) {}
        nestflag = 0;
        return (NULL);                            /* Old block is left as is */
      }
    }
    nestflag = 0;
  }

  return (reallocptr (oldptr, newsiz));
}
