/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Preloaded allocation failure.  The allocation of index FAILALLOC_NTH
**  (from 0, which is the default) among those that the function named
**  FAILALLOC_FUNC requests itself, by calling malloc(), calloc() or
**  realloc(), fails: it returns NULL.  When FAILALLOC_CALL is "malloc",
**  "calloc" or "realloc", only the calls to that routine are counted.
**  All the other allocations of the process are served.  failalloc_nbr
**  counts the failures made.
**
**  The function is looked for in the symbol tables of the Scotch libraries
**  (libscotch*, libptscotch*) of the process, so that it may be a static
**  function of a library which has not been stripped.
**
**  The program finds failalloc_nbr with dlsym (RTLD_DEFAULT, ...), so that
**  it links without this library.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define FAILALLOC_LIBNBR            8

volatile long               failalloc_nbr = 0;

static void *               (* mallocptr)  (size_t)         = NULL;
static void *               (* callocptr)  (size_t, size_t) = NULL;
static void *               (* reallocptr) (void *, size_t) = NULL;
static void                 (* freeptr)    (void *)         = NULL;
static int                  initval = 0;          /* 0: real routines not known; 1: looking for them; 2: known */
static char                 boottab[65536];       /* Zeroed memory for dlsym() while it looks for them           */
static size_t               bootpos = 0;
static const char *         funcptr = NULL;       /* Name of the function an allocation of which fails */
static const char *         callptr = NULL;       /* Name of the allocation routine, or NULL for any   */
static long                 failnum = 0;          /* Index of that allocation                          */
static volatile long        callnbr = 0;          /* Number of allocations of the function so far      */
static struct {
  void *                    baseptr;              /* Load address of library            */
  const char *              funcbas;              /* Start of function in it, or NULL   */
  const char *              funcend;              /* End of function                    */
}                           libtab[FAILALLOC_LIBNBR]; /* Scotch libraries seen so far */
static int                  libnbr = 0;
static volatile int         lockval = 0;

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

/* Look for the function in the symbol tables of
** the given library file, loaded at the given
** address, and record what was found.
*/

static void
failLibLoad (
const char * const          nameptr,
void * const                baseptr)
{
  struct stat         statdat;
  const char *        fileptr;
  const ElfW(Ehdr) *  ehdrptr;
  const ElfW(Shdr) *  shdrtab;
  int                 shdrnum;
  int                 filenum;

  libtab[libnbr].baseptr = baseptr;
  libtab[libnbr].funcbas =
  libtab[libnbr].funcend = NULL;

  if ((filenum = open (nameptr, O_RDONLY)) >= 0) {
    if ((fstat (filenum, &statdat) == 0) &&
        ((fileptr = (const char *) mmap (NULL, (size_t) statdat.st_size, PROT_READ, MAP_PRIVATE, filenum, 0)) != (const char *) MAP_FAILED)) {
      ehdrptr = (const ElfW(Ehdr) *) fileptr;
      shdrtab = (const ElfW(Shdr) *) (fileptr + ehdrptr->e_shoff);
      for (shdrnum = 0; shdrnum < (int) ehdrptr->e_shnum; shdrnum ++) {
        const ElfW(Sym) *   symbtab;
        const char *        strgtab;
        size_t              symbnbr;
        size_t              symbnum;

        if ((shdrtab[shdrnum].sh_type != SHT_SYMTAB) &&
            (shdrtab[shdrnum].sh_type != SHT_DYNSYM))
          continue;
        symbtab = (const ElfW(Sym) *) (fileptr + shdrtab[shdrnum].sh_offset);
        symbnbr = shdrtab[shdrnum].sh_size / sizeof (ElfW(Sym));
        strgtab = fileptr + shdrtab[shdrtab[shdrnum].sh_link].sh_offset;
        for (symbnum = 0; symbnum < symbnbr; symbnum ++) {
          if ((ELF64_ST_TYPE (symbtab[symbnum].st_info) == STT_FUNC) &&
              (symbtab[symbnum].st_shndx != SHN_UNDEF) &&
              (strcmp (strgtab + symbtab[symbnum].st_name, funcptr) == 0)) {
            libtab[libnbr].funcbas = (const char *) baseptr + symbtab[symbnum].st_value;
            libtab[libnbr].funcend = libtab[libnbr].funcbas + symbtab[symbnum].st_size;
          }
        }
      }
      munmap ((void *) fileptr, (size_t) statdat.st_size);
    }
    close (filenum);
  }
  libnbr ++;
}

/* Tell whether the allocation requested
** from the given address must fail.
*/

static int
failTest (
const char * const          callstr,
void * const                addrptr)
{
  Dl_info             infodat;
  const char *        nameptr;
  char                bufftab[160];
  int                 buffnbr;
  int                 libnum;

  if (funcptr == NULL) {                          /* Not in failInit(): the first allocation of a sanitized program comes before its environment is set */
    const char *        charptr;

    if ((funcptr = getenv ("FAILALLOC_FUNC")) == NULL)
      return (0);
    callptr = getenv ("FAILALLOC_CALL");
    failnum = ((charptr = getenv ("FAILALLOC_NTH")) != NULL) ? atol (charptr) : 0;
  }
  if (((callptr != NULL) && (strcmp (callptr, callstr) != 0)) ||
      (dladdr (addrptr, &infodat) == 0) || (infodat.dli_fname == NULL))
    return (0);
  nameptr = strrchr (infodat.dli_fname, '/');
  nameptr = (nameptr != NULL) ? (nameptr + 1) : infodat.dli_fname;
  if ((strncmp (nameptr, "libscotch", 9) != 0) && (strncmp (nameptr, "libptscotch", 11) != 0))
    return (0);

  while (__sync_lock_test_and_set (&lockval, 1) != 0) ;
  for (libnum = 0; libnum < libnbr; libnum ++) {
    if (libtab[libnum].baseptr == infodat.dli_fbase)
      break;
  }
  if ((libnum == libnbr) && (libnbr < FAILALLOC_LIBNBR))
    failLibLoad (infodat.dli_fname, infodat.dli_fbase);
  __sync_lock_release (&lockval);

  if ((libnum >= libnbr) ||
      ((const char *) addrptr <  libtab[libnum].funcbas) ||
      ((const char *) addrptr >= libtab[libnum].funcend))
    return (0);
  if (__sync_fetch_and_add (&callnbr, 1) != failnum)
    return (0);

  __sync_fetch_and_add (&failalloc_nbr, 1);
  buffnbr = snprintf (bufftab, sizeof (bufftab), "failalloc: %s() %ld of %s fails\n", callstr, failnum, funcptr);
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
  if (failTest ("malloc", __builtin_return_address (0)) != 0)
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
  if (failTest ("calloc", __builtin_return_address (0)) != 0)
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
  if (failTest ("realloc", __builtin_return_address (0)) != 0)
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
