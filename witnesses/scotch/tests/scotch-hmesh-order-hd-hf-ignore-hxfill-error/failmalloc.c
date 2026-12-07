/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  LD_PRELOAD shim: make malloc() return NULL when it is called from a
**  given function.  FAIL_IN is the symbol name of that function, as the
**  dynamic linker knows it (libscotch's internal routines are prefixed:
**  "_SCOTCHcontextThreadInit2"); FAIL_NTH is the rank of the call to fail
**  among the calls made from that function (1 by default).  Naming the
**  caller rather than counting all allocations keeps the injection at the
**  same place whatever the C library allocates on its own.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void * (*    realmalloc) (size_t) = NULL;
static char         bootbuf[65536];               /* dlsym() needs memory before the real malloc() is known */
static size_t       bootpos = 0;
static int          initing = 0;
static const char * failnam = NULL;               /* Name of the function whose allocation fails */
static int          failnth = 1;                  /* Rank of the failing call from that function */
static int          callnbr = 0;                  /* Number of calls seen from that function     */
static __thread int looking = 0;                  /* dladdr() must not recurse into the lookup   */

void *
malloc (
size_t              n)
{
  if (realmalloc == NULL) {
    if (initing) {
      void *              p;

      p = bootbuf + bootpos;
      bootpos += (n + 15) & ~ ((size_t) 15);
      return (p);
    }
    initing = 1;
    realmalloc = (void * (*) (size_t)) dlsym (RTLD_NEXT, "malloc");
    failnam = getenv ("FAIL_IN");
    if (getenv ("FAIL_NTH") != NULL)
      failnth = atoi (getenv ("FAIL_NTH"));
    initing = 0;
  }

  if ((failnam != NULL) && (looking == 0)) {
    Dl_info             infodat;

    looking = 1;
    if ((dladdr (__builtin_return_address (0), &infodat) != 0) &&
        (infodat.dli_sname != NULL) &&
        (strcmp (infodat.dli_sname, failnam) == 0) &&
        (++ callnbr == failnth)) {
      looking = 0;
      fprintf (stderr, "failmalloc: failing malloc (%zu) call #%d from %s\n", n, callnbr, failnam);
      return (NULL);
    }
    looking = 0;
  }

  return (realmalloc (n));
}
