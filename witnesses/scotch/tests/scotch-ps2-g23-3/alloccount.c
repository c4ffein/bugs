/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Preloaded allocation counter.  While the program has set alloccount_armed
**  to 1, every block that libscotch or libptscotch gets from malloc(),
**  calloc() or realloc() is recorded, and dropped from the record when
**  it is freed.  alloccount_live() returns the number of recorded blocks
**  which have not been freed.  Blocks allocated by any other library
**  (the MPI library and its threads) are not recorded.
**
**  The program finds the two symbols with dlsym (RTLD_DEFAULT, ...), so
**  that it links without this library.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

#define ALLOCCOUNT_SLOTNBR          16384         /* Power of two */

volatile long               alloccount_armed = 0;

static void *               (* mallocptr)  (size_t)         = NULL;
static void *               (* callocptr)  (size_t, size_t) = NULL;
static void *               (* reallocptr) (void *, size_t) = NULL;
static void                 (* freeptr)    (void *)         = NULL;
static int                  initval = 0;          /* 0: real routines not known; 1: looking for them; 2: known */
static char                 boottab[65536];       /* Zeroed memory for dlsym() while it looks for them           */
static size_t               bootpos = 0;
static void *               slottab[ALLOCCOUNT_SLOTNBR]; /* Recorded blocks: open addressing; NULL: never used; SLOTFREE: freed */
static long                 slotnbr = 0;          /* Number of recorded blocks */
static volatile int         lockval = 0;

#define SLOTFREE                    ((void *) slottab)

static void
allocLock (void)
{
  while (__sync_lock_test_and_set (&lockval, 1) != 0) ;
}

static void
allocUnlock (void)
{
  __sync_lock_release (&lockval);
}

static void
allocInit (void)
{
  initval    = 1;
  mallocptr  = (void * (*) (size_t))         dlsym (RTLD_NEXT, "malloc");
  callocptr  = (void * (*) (size_t, size_t)) dlsym (RTLD_NEXT, "calloc");
  reallocptr = (void * (*) (void *, size_t)) dlsym (RTLD_NEXT, "realloc");
  freeptr    = (void (*) (void *))           dlsym (RTLD_NEXT, "free");
  initval    = 2;
}

static void *
allocBoot (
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
allocIsBoot (
const void * const          ptr)
{
  return (((const char *) ptr >= boottab) && ((const char *) ptr < boottab + sizeof (boottab)));
}

/* Tell whether the caller of the allocation
** routine belongs to a Scotch library.
*/

static int
allocIsScotch (
void * const                addrptr)
{
  Dl_info             infodat;
  const char *        nameptr;

  if ((dladdr (addrptr, &infodat) == 0) || (infodat.dli_fname == NULL))
    return (0);
  nameptr = strrchr (infodat.dli_fname, '/');
  nameptr = (nameptr != NULL) ? (nameptr + 1) : infodat.dli_fname;
  return ((strncmp (nameptr, "libscotch", 9) == 0) || (strncmp (nameptr, "libptscotch", 11) == 0));
}

static void
allocRecord (
void * const                ptr)
{
  size_t              slotnum;

  if (ptr == NULL)
    return;
  allocLock ();
  for (slotnum = ((size_t) ptr >> 4) & (ALLOCCOUNT_SLOTNBR - 1);
       (slottab[slotnum] != NULL) && (slottab[slotnum] != SLOTFREE);
       slotnum = (slotnum + 1) & (ALLOCCOUNT_SLOTNBR - 1)) ;
  slottab[slotnum] = ptr;
  slotnbr ++;
  allocUnlock ();
}

static int
allocForget (
void * const                ptr)
{
  size_t              slotnum;
  int                 o;

  if ((ptr == NULL) || (slotnbr == 0))
    return (0);
  o = 0;
  allocLock ();
  for (slotnum = ((size_t) ptr >> 4) & (ALLOCCOUNT_SLOTNBR - 1);
       slottab[slotnum] != NULL; slotnum = (slotnum + 1) & (ALLOCCOUNT_SLOTNBR - 1)) {
    if (slottab[slotnum] == ptr) {
      slottab[slotnum] = SLOTFREE;
      slotnbr --;
      o = 1;
      break;
    }
  }
  allocUnlock ();
  return (o);
}

long
alloccount_live (void)
{
  return (slotnbr);
}

void *
malloc (
size_t                      size)
{
  void *              ptr;

  if (initval != 2) {
    if (initval == 1)
      return (allocBoot (size));
    allocInit ();
  }
  ptr = mallocptr (size);
  if ((alloccount_armed != 0) && (allocIsScotch (__builtin_return_address (0)) != 0))
    allocRecord (ptr);
  return (ptr);
}

void *
calloc (
size_t                      nmemb,
size_t                      size)
{
  void *              ptr;

  if (initval != 2) {
    if (initval == 1)
      return (allocBoot (nmemb * size));
    allocInit ();
  }
  ptr = callocptr (nmemb, size);
  if ((alloccount_armed != 0) && (allocIsScotch (__builtin_return_address (0)) != 0))
    allocRecord (ptr);
  return (ptr);
}

void *
realloc (
void *                      oldptr,
size_t                      size)
{
  void *              ptr;
  int                 recotrue;

  if (initval != 2) {
    if (initval == 1)
      return (allocBoot (size));                  /* Never seen: dlsym() does not resize */
    allocInit ();
  }
  if (allocIsBoot (oldptr) != 0) {                /* Blocks of boottab[] are never resized in practice */
    if ((ptr = mallocptr (size)) != NULL)
      memcpy (ptr, oldptr, ((size_t) (boottab + sizeof (boottab) - (char *) oldptr) < size) ? (size_t) (boottab + sizeof (boottab) - (char *) oldptr) : size);
    return (ptr);
  }
  recotrue = ((alloccount_armed != 0) && (allocIsScotch (__builtin_return_address (0)) != 0));
  ptr = reallocptr (oldptr, size);
  if (ptr != NULL) {                              /* Old block is gone: a recorded block stays recorded */
    if ((allocForget (oldptr) != 0) || (recotrue != 0))
      allocRecord (ptr);
  }
  return (ptr);
}

void
free (
void *                      ptr)
{
  if ((ptr == NULL) || (allocIsBoot (ptr) != 0) || (initval == 1))
    return;
  if (initval == 0)
    allocInit ();
  allocForget (ptr);
  freeptr (ptr);
}
