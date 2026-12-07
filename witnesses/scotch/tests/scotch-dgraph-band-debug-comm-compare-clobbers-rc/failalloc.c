/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Preloaded allocation failure.  The allocation of index FAILALLOC_NTH
**  (from 0, which is the default) among those that the function named
**  FAILALLOC_FUNC requests itself, by calling malloc(), calloc() or
**  realloc(), fails: it returns NULL.  All the other allocations of the
**  process are served.  failalloc_nbr counts the failures made.
**
**  The program finds failalloc_nbr with dlsym (RTLD_DEFAULT, ...), so that
**  it links without this library.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

volatile long               failalloc_nbr = 0;

static void *               (* mallocptr)  (size_t)         = NULL;
static void *               (* callocptr)  (size_t, size_t) = NULL;
static void *               (* reallocptr) (void *, size_t) = NULL;
static void                 (* freeptr)    (void *)         = NULL;
static int                  initval = 0;          /* 0: real routines not known; 1: looking for them; 2: known */
static char                 boottab[65536];       /* Zeroed memory for dlsym() while it looks for them           */
static size_t               bootpos = 0;
static const char *         funcptr = NULL;       /* Name of the function an allocation of which fails */
static long                 failnum = 0;          /* Index of that allocation                          */
static volatile long        callnbr = 0;          /* Number of allocations of the function so far      */

static void
failInit (void)
{
  initval    = 1;
  mallocptr  = (void * (*) (size_t))         dlsym (RTLD_NEXT, "malloc");
  callocptr  = (void * (*) (size_t, size_t)) dlsym (RTLD_NEXT, "calloc");
  reallocptr = (void * (*) (void *, size_t)) dlsym (RTLD_NEXT, "realloc");
  freeptr    = (void (*) (void *))           dlsym (RTLD_NEXT, "free");
  initval    = 2;
}

static void *
failBoot (
size_t                      size)
{
  void *              ptr;

  ptr      = boottab + bootpos;
  bootpos += (size + 15) & ~((size_t) 15);
  if (bootpos > sizeof (boottab))
    abort ();
  return (ptr);
}

static int
failIsBoot (
const void * const          ptr)
{
  return (((const char *) ptr >= boottab) && ((const char *) ptr < boottab + sizeof (boottab)));
}

/* Tell whether the allocation requested
** from the given address must fail.
*/

static int
failTest (
void * const                addrptr)
{
  Dl_info             infodat;
  char                bufftab[160];
  int                 buffnbr;

  if (funcptr == NULL) {                          /* Not in failInit(): the first allocation of a sanitized program comes before its environment is set */
    const char *        charptr;

    if ((funcptr = getenv ("FAILALLOC_FUNC")) == NULL)
      return (0);
    failnum = ((charptr = getenv ("FAILALLOC_NTH")) != NULL) ? atol (charptr) : 0;
  }
  if ((dladdr (addrptr, &infodat) == 0) || (infodat.dli_sname == NULL) ||
      (strcmp (infodat.dli_sname, funcptr) != 0))
    return (0);
  if (__sync_fetch_and_add (&callnbr, 1) != failnum)
    return (0);

  __sync_fetch_and_add (&failalloc_nbr, 1);
  buffnbr = snprintf (bufftab, sizeof (bufftab), "failalloc: allocation %ld of %s fails\n", failnum, funcptr);
  if (write (2, bufftab, (size_t) buffnbr) < 0) {}
  return (1);
}

void *
malloc (
size_t                      size)
{
  if (initval != 2) {
    if (initval == 1)
      return (failBoot (size));
    failInit ();
  }
  if (failTest (__builtin_return_address (0)) != 0)
    return (NULL);
  return (mallocptr (size));
}

void *
calloc (
size_t                      nmemb,
size_t                      size)
{
  if (initval != 2) {
    if (initval == 1)
      return (failBoot (nmemb * size));
    failInit ();
  }
  if (failTest (__builtin_return_address (0)) != 0)
    return (NULL);
  return (callocptr (nmemb, size));
}

void *
realloc (
void *                      oldptr,
size_t                      size)
{
  void *              ptr;

  if (initval != 2) {
    if (initval == 1)
      return (failBoot (size));                   /* Never seen: dlsym() does not resize */
    failInit ();
  }
  if (failIsBoot (oldptr) != 0) {                 /* Blocks of boottab[] are never resized in practice */
    if ((ptr = mallocptr (size)) != NULL)
      memcpy (ptr, oldptr, ((size_t) (boottab + sizeof (boottab) - (char *) oldptr) < size) ? (size_t) (boottab + sizeof (boottab) - (char *) oldptr) : size);
    return (ptr);
  }
  if (failTest (__builtin_return_address (0)) != 0)
    return (NULL);
  return (reallocptr (oldptr, size));
}

void
free (
void *                      ptr)
{
  if ((ptr == NULL) || (failIsBoot (ptr) != 0) || (initval == 1))
    return;
  if (initval == 0)
    failInit ();
  freeptr (ptr);
}
