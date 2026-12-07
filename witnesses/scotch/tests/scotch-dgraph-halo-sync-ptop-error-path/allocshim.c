/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Allocation shim of the tests, to be preloaded (LD_PRELOAD) into the
**  test program.  It does two things, on the allocations made by the
**  Scotch libraries only.
**
**  It makes one allocation fail, chosen by the environment:
**    FI_FUNC  routine whose allocation fails, named as in the sources
**             ("dgraphFold2"), static or not.  The allocations made
**             through memAllocGroup() and memReallocGroup() belong to
**             the routine that called these;
**    FI_NTH   which one, counting from 0 the allocations of that routine
**             in the process (default 0);
**    FI_RANK  MPI rank of the process in which it fails (default: all);
**    FI_LOG   when 1, every allocation seen in that process is named on
**             the standard error stream.
**  fi_failed () is the number of allocations made to fail so far.
**
**  It records the blocks allocated and not yet freed:
**    fi_track (1) starts recording, fi_track (0) stops;
**    fi_live ()   is the number of recorded blocks still allocated.
**
**  A test declares these routines as weak symbols, to link without the
**  shim.
**
**  The Scotch libraries are those named libscotch*, libptscotch*,
**  libesmumps* and libptesmumps*, plus any other library of LD_PRELOAD:
**  a fixed routine loaded over the libraries is still one of theirs.
**
**  Callers are found through the frame pointers, which the libraries
**  must therefore keep (-fno-omit-frame-pointer), and named from the
**  symbol table of the library file (not stripped).
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define FI_TABSIZ                   4096
#define FI_LIBNBR                   8

typedef struct FiLib_ {
  void *                    baseptr;              /* Load address of library            */
  const ElfW(Sym) *         symbtab;              /* Symbol table of library file       */
  size_t                    symbnbr;
  const char *              nametab;              /* Its string table                   */
} FiLib;

static void *               (* fi_malloc)  (size_t) = NULL;
static void *               (* fi_realloc) (void *, size_t) = NULL;
static void *               (* fi_calloc)  (size_t, size_t) = NULL;
static void                 (* fi_free)    (void *) = NULL;
static int                  fi_init = 0;          /* 1 during set-up, 2 once set-up is done     */
static char                 fi_boottab[65536];    /* Serves the allocations of dlsym() itself   */
static size_t               fi_bootoff = 0;

static const char *         fi_funcptr = NULL;    /* FI_FUNC                                    */
static long                 fi_nthnum  = 0;       /* FI_NTH                                     */
static long                 fi_seennbr = 0;       /* Allocations of FI_FUNC seen so far         */
static long                 fi_failnbr = 0;       /* Allocations made to fail                   */
static FiLib                fi_libtab[FI_LIBNBR]; /* Libraries the symbol tables of which are known */
static int                  fi_libnbr = 0;
static int                  fi_ranknum = -1;      /* FI_RANK                                    */
static int                  fi_logval  = 0;       /* FI_LOG: name every allocation seen         */
static int                  fi_proclocnum = 0;    /* Rank of this process                       */
static char                 fi_preltab[4096];     /* LD_PRELOAD: what is loaded over the libraries */

static volatile int         fi_trackval = 0;      /* Flag set while recording                   */
static void *               fi_blocktab[FI_TABSIZ]; /* Recorded blocks                          */
static int                  fi_blocknbr = 0;
static pthread_mutex_t      fi_mutedat = PTHREAD_MUTEX_INITIALIZER;
static __thread int         fi_busyval __attribute__ ((tls_model ("initial-exec"))) = 0; /* Set while in the shim */

static
void
fi_setup (void)
{
  fi_init = 1;                                    /* dlsym() may allocate memory */
  fi_malloc  = (void * (*) (size_t))         dlsym (RTLD_NEXT, "malloc");
  fi_realloc = (void * (*) (void *, size_t)) dlsym (RTLD_NEXT, "realloc");
  fi_calloc  = (void * (*) (size_t, size_t)) dlsym (RTLD_NEXT, "calloc");
  fi_free    = (void (*) (void *))           dlsym (RTLD_NEXT, "free");
  fi_init = 2;
}

/* The environment is read when the shim is loaded,
** and not at the time of the first allocation, which
** may take place before the environment is set.
*/

__attribute__ ((constructor))
static
void
fi_environ (void)
{
  const char *        envptr;

  if (((envptr = getenv ("FI_FUNC")) != NULL) && (envptr[0] != '\0'))
    fi_funcptr = envptr;
  if ((envptr = getenv ("FI_NTH")) != NULL)
    fi_nthnum = atol (envptr);
  if ((envptr = getenv ("FI_RANK")) != NULL)
    fi_ranknum = atoi (envptr);
  if ((envptr = getenv ("FI_LOG")) != NULL)
    fi_logval = atoi (envptr);
  if (((envptr = getenv ("OMPI_COMM_WORLD_RANK")) != NULL) ||
      ((envptr = getenv ("PMIX_RANK"))            != NULL) ||
      ((envptr = getenv ("PMI_RANK"))             != NULL))
    fi_proclocnum = atoi (envptr);
  if ((envptr = getenv ("LD_PRELOAD")) != NULL) {
    strncpy (fi_preltab, envptr, sizeof (fi_preltab) - 1);
    fi_preltab[sizeof (fi_preltab) - 1] = '\0';
  }
}

static
int
fi_isboot (
const void * const          blokptr)
{
  return (((const char *) blokptr >= fi_boottab) && ((const char *) blokptr < fi_boottab + sizeof (fi_boottab)));
}

/* This routine returns the name of the routine
** that holds the given address, from the symbol
** table of the library file, since dladdr() does
** not know of static routines.
** It returns NULL if the name cannot be found.
*/

static
const char *
fi_name (
const Dl_info * const       infoptr,
const void * const          addrptr)
{
  const FiLib *       libptr;
  ElfW(Addr)          addrval;
  size_t              symbnum;
  int                 libnum;

  for (libnum = 0; libnum < fi_libnbr; libnum ++) {
    if (fi_libtab[libnum].baseptr == infoptr->dli_fbase)
      break;
  }
  if (libnum >= fi_libnbr) {                      /* If library not known yet, map its file */
    const ElfW(Ehdr) *  ehdrptr;
    const ElfW(Shdr) *  shdrtab;
    struct stat         statdat;
    int                 fildes;
    int                 shdrnum;

    if (fi_libnbr >= FI_LIBNBR)
      return (NULL);
    fi_libtab[libnum].baseptr = infoptr->dli_fbase;
    fi_libtab[libnum].symbnbr = 0;
    fi_libnbr ++;

    if ((fildes = open (infoptr->dli_fname, O_RDONLY)) < 0)
      return (NULL);
    ehdrptr = MAP_FAILED;
    if (fstat (fildes, &statdat) == 0)
      ehdrptr = (const ElfW(Ehdr) *) mmap (NULL, statdat.st_size, PROT_READ, MAP_PRIVATE, fildes, 0);
    close (fildes);
    if (ehdrptr == MAP_FAILED)
      return (NULL);
    shdrtab = (const ElfW(Shdr) *) ((const char *) ehdrptr + ehdrptr->e_shoff);
    for (shdrnum = 0; shdrnum < ehdrptr->e_shnum; shdrnum ++) {
      if (shdrtab[shdrnum].sh_type == SHT_SYMTAB) {
        fi_libtab[libnum].symbtab = (const ElfW(Sym) *) ((const char *) ehdrptr + shdrtab[shdrnum].sh_offset);
        fi_libtab[libnum].symbnbr = shdrtab[shdrnum].sh_size / sizeof (ElfW(Sym));
        fi_libtab[libnum].nametab = (const char *) ehdrptr + shdrtab[shdrtab[shdrnum].sh_link].sh_offset;
        break;
      }
    }
  }
  libptr  = &fi_libtab[libnum];
  addrval = (ElfW(Addr)) ((const char *) addrptr - (const char *) infoptr->dli_fbase);
  for (symbnum = 0; symbnum < libptr->symbnbr; symbnum ++) {
    const ElfW(Sym) *   symbptr;

    symbptr = &libptr->symbtab[symbnum];
    if ((ELF64_ST_TYPE (symbptr->st_info) == STT_FUNC) &&
        (addrval >= symbptr->st_value) && (addrval < symbptr->st_value + symbptr->st_size))
      return (libptr->nametab + symbptr->st_name);
  }

  return (NULL);
}

/* This routine tells whether the given library
** file was preloaded along with the shim.
*/

static
int
fi_preloaded (
const char * const          fileptr)
{
  Dl_info             selfdat;

  if ((fi_preltab[0] == '\0') || (strstr (fi_preltab, fileptr) == NULL))
    return (0);
  if ((dladdr ((void *) &fi_preltab, &selfdat) != 0) && (selfdat.dli_fname != NULL) &&
      (strcmp (selfdat.dli_fname, fileptr) == 0)) /* If it is the shim itself */
    return (0);

  return (1);
}

/* This routine returns the name of the routine
** of the Scotch libraries that asks for memory,
** or NULL if the caller is not a routine of these
** libraries.
*/

static
const char *
fi_caller (
void ** const               frameptr)             /* Frame of malloc() or realloc() */
{
  Dl_info             infodat;
  const char *        nameptr;
  void **             frametmp;

  frametmp = frameptr;
  if ((dladdr (frametmp[1], &infodat) == 0) || (infodat.dli_fname == NULL))
    return (NULL);
  nameptr = strrchr (infodat.dli_fname, '/');
  nameptr = (nameptr != NULL) ? (nameptr + 1) : infodat.dli_fname;
  if ((strncmp (nameptr, "libscotch", 9) != 0) && (strncmp (nameptr, "libptscotch", 11) != 0) &&
      (strncmp (nameptr, "libesmumps", 10) != 0) && (strncmp (nameptr, "libptesmumps", 12) != 0) &&
      (fi_preloaded (infodat.dli_fname) == 0))
    return (NULL);
  if (fi_funcptr == NULL)                         /* If names are of no use */
    return ("");

  pthread_mutex_lock (&fi_mutedat);
  nameptr = fi_name (&infodat, frametmp[1]);
  if ((nameptr != NULL) &&
      ((strcmp (nameptr, "_SCOTCHmemAllocGroup")   == 0) || /* Allocation belongs to the caller */
       (strcmp (nameptr, "_SCOTCHmemReallocGroup") == 0))) {
    frametmp = (void **) frametmp[0];
    nameptr  = (dladdr (frametmp[1], &infodat) != 0) ? fi_name (&infodat, frametmp[1]) : NULL;
  }
  pthread_mutex_unlock (&fi_mutedat);
  if (nameptr == NULL)
    return ("");
  if (strncmp (nameptr, "_SCOTCH", 7) == 0)       /* Internal routines are renamed */
    nameptr += 7;

  return (nameptr);
}

/* This routine tells whether the allocation
** asked by the given routine must fail.
*/

static
int
fi_fail (
const char * const          nameptr)
{
  int                 o;

  if ((fi_funcptr == NULL) || (nameptr == NULL) ||
      ((fi_ranknum >= 0) && (fi_ranknum != fi_proclocnum)))
    return (0);
  if (fi_logval != 0)
    fprintf (stderr, "allocshim: process %d: allocation in %s\n", fi_proclocnum, nameptr);
  if (strcmp (nameptr, fi_funcptr) != 0)
    return (0);

  pthread_mutex_lock (&fi_mutedat);
  o = (fi_seennbr ++ == fi_nthnum);
  fi_failnbr += o;
  pthread_mutex_unlock (&fi_mutedat);
  if (o != 0)
    fprintf (stderr, "allocshim: process %d: allocation %ld of %s fails\n", fi_proclocnum, fi_nthnum, nameptr);

  return (o);
}

static
void
fi_blockAdd (
void * const                blokptr)
{
  pthread_mutex_lock (&fi_mutedat);
  if (fi_blocknbr >= FI_TABSIZ) {
    fprintf (stderr, "allocshim: too many blocks\n");
    abort ();
  }
  fi_blocktab[fi_blocknbr ++] = blokptr;
  pthread_mutex_unlock (&fi_mutedat);
}

static
int
fi_blockDel (
const void * const          blokptr)
{
  int                 bloknum;
  int                 o;

  if (fi_blocknbr == 0)
    return (0);

  o = 0;
  pthread_mutex_lock (&fi_mutedat);
  for (bloknum = 0; bloknum < fi_blocknbr; bloknum ++) {
    if (fi_blocktab[bloknum] == blokptr) {
      fi_blocktab[bloknum] = fi_blocktab[-- fi_blocknbr];
      o = 1;
      break;
    }
  }
  pthread_mutex_unlock (&fi_mutedat);

  return (o);
}

void
fi_track (
int                         flagval)
{
  fi_trackval = flagval;
}

long
fi_live (void)
{
  return ((long) fi_blocknbr);
}

long
fi_failed (void)
{
  return (fi_failnbr);
}

void *
malloc (
size_t                      sizeval)
{
  const char *        nameptr;
  void *              blokptr;

  if (fi_init != 2) {
    if (fi_init == 1) {                           /* While dlsym() runs */
      if (fi_bootoff + sizeval + 16 > sizeof (fi_boottab))
        return (NULL);
      blokptr = fi_boottab + fi_bootoff;
      fi_bootoff += (sizeval + 15) & ~ ((size_t) 15);
      return (blokptr);
    }
    fi_setup ();
  }
  if (((fi_funcptr == NULL) && (fi_trackval == 0)) || (fi_busyval != 0))
    return (fi_malloc (sizeval));

  fi_busyval = 1;
  nameptr = fi_caller ((void **) __builtin_frame_address (0));
  if (fi_fail (nameptr) != 0)
    blokptr = NULL;
  else {
    blokptr = fi_malloc (sizeval);
    if ((blokptr != NULL) && (nameptr != NULL) && (fi_trackval != 0))
      fi_blockAdd (blokptr);
  }
  fi_busyval = 0;

  return (blokptr);
}

void *
calloc (
size_t                      nmemb,
size_t                      sizeval)
{
  if (fi_init == 1)                               /* While dlsym() runs: bootstrap area is zeroed */
    return (malloc (nmemb * sizeval));
  if (fi_init == 0)
    fi_setup ();
  return (fi_calloc (nmemb, sizeval));            /* Scotch does not use calloc() */
}

void
free (
void *                      blokptr)
{
  if ((blokptr == NULL) || (fi_isboot (blokptr) != 0))
    return;
  if (fi_init != 2)
    fi_setup ();
  fi_blockDel (blokptr);
  fi_free (blokptr);
}

void *
realloc (
void *                      oldptr,
size_t                      sizeval)
{
  const char *        nameptr;
  void *              blokptr;

  if (fi_init != 2)
    fi_setup ();
  if (fi_isboot (oldptr) != 0) {
    if ((blokptr = fi_malloc (sizeval)) != NULL)
      memcpy (blokptr, oldptr, sizeval);
    return (blokptr);
  }
  if (((fi_funcptr == NULL) && (fi_trackval == 0) && (fi_blocknbr == 0)) || (fi_busyval != 0))
    return (fi_realloc (oldptr, sizeval));

  fi_busyval = 1;
  nameptr = fi_caller ((void **) __builtin_frame_address (0));
  if (fi_fail (nameptr) != 0)
    blokptr = NULL;                               /* A failed realloc() leaves the old block as it is */
  else {
    blokptr = fi_realloc (oldptr, sizeval);
    if (blokptr != NULL) {
      if (((oldptr != NULL) && (fi_blockDel (oldptr) != 0)) ||
          ((oldptr == NULL) && (nameptr != NULL) && (fi_trackval != 0)))
        fi_blockAdd (blokptr);
    }
  }
  fi_busyval = 0;

  return (blokptr);
}
