/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/* fishim: a preloaded malloc () / calloc () / realloc () that makes one
** allocation of the Scotch libraries fail.
**
** A test program drives it through fishim.h: fiArm (nth), the call under
** test, fiDisarm (). A program that cannot be changed is driven by the
** environment:
**   FI_ARM   set: armed from the start
**   FI_NTH   index, from 0, of the counted allocation that fails once armed
**   FI_RANK  the only process on which allocations fail (its rank in
**            MPI_COMM_WORLD, as Open MPI and MPICH export it); all when unset
**   FI_FROM  count only the allocations whose call of malloc () is in a
**            routine whose symbol name contains this string
**            (FI_FROM=vmeshSeparateFm, FI_NTH=0: the first malloc () of that
**            routine; FI_FROM=memAllocGroup: the group allocations). A
**            static routine has no name here: it goes by the exported
**            routine before it in the library, which FI_LOG shows
**   FI_FOR   count only the allocations made for such a routine: by its own
**            malloc (), or by the memAllocGroup () and the like it calls
**   FI_ALSO  count also the allocations made from the files whose path
**            contains this string (a test program that holds a library
**            source file of its own)
**   FI_LOG   set to 1: print every counted allocation
**
** Counted: the allocations whose caller is in a Scotch library (lib*scotch*,
** lib*esmumps*) or in another preloaded library (a fix loaded over them).
** Not counted: those of the test program, of the C and MPI libraries.
**
** Under ASan the run needs ASAN_OPTIONS=verify_asan_link_order=0 (the runner
** sets it).
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <execinfo.h>

extern char **      environ;

volatile long       fi_armed = 0;                 /* Set by fiArm (), or by FI_ARM         */
volatile long       fi_seen  = 0;                 /* Counted allocations since armed       */
volatile long       fi_nth   = -1;                /* The one that fails; -1: none          */

static long         fi_rank    = -1;
static long         fi_log     = 0;
static const char * fi_from    = NULL;
static const char * fi_for     = NULL;
static const char * fi_also    = NULL;
static char         fi_preload[4096];             /* Copy of LD_PRELOAD                    */
static int          fi_envread = 0;
static int          fi_init    = 0;
static int          fi_insetup = 0;
static volatile int fi_busy    = 0;               /* In a call of the shim that may allocate */
static void *       (* real_malloc)  (size_t) = NULL;
static void *       (* real_realloc) (void *, size_t) = NULL;
static void *       (* real_calloc)  (size_t, size_t) = NULL;
static void         (* real_free)    (void *) = NULL;
static char         bootbuf[65536];               /* What dlsym () allocates during set-up */
static size_t       bootoff = 0;

static
int
fi_myrank (void)
{
  const char *        s;

  if ((s = getenv ("OMPI_COMM_WORLD_RANK")) == NULL)
    s = getenv ("PMI_RANK");
  return ((s != NULL) ? atoi (s) : 0);
}

/* On a build without sanitizer, say where a crash happened. */

static
void
fi_signal (
int                 sig)
{
  void *              tab[64];
  int                 n;

  n = backtrace (tab, 64);
  fprintf (stderr, "fishim: rank %d: signal %d, backtrace:\n", fi_myrank (), sig);
  backtrace_symbols_fd (tab, n, 2);
  signal (sig, SIG_DFL);
  raise  (sig);
}

__attribute__ ((constructor))
static
void
fi_ctor (void)
{
  if (dlsym (RTLD_DEFAULT, "__asan_init") != NULL) /* ASan reports crashes itself */
    return;
  signal (SIGSEGV, fi_signal);
  signal (SIGBUS,  fi_signal);
  signal (SIGABRT, fi_signal);
}

/* The real routines are looked up at the first allocation of the process.
** dlsym () may allocate: what it asks for meanwhile comes from bootbuf.
*/

static
void
fi_setup (void)
{
  fi_insetup   = 1;
  real_malloc  = (void * (*) (size_t))         dlsym (RTLD_NEXT, "malloc");
  real_realloc = (void * (*) (void *, size_t)) dlsym (RTLD_NEXT, "realloc");
  real_calloc  = (void * (*) (size_t, size_t)) dlsym (RTLD_NEXT, "calloc");
  real_free    = (void (*) (void *))           dlsym (RTLD_NEXT, "free");
  fi_insetup   = 0;
  fi_init      = 1;
}

static
void *
fi_boot (
size_t              n)
{
  void *              p;

  if (bootoff + n + 16 > sizeof (bootbuf))
    return (NULL);
  p = bootbuf + bootoff;                          /* Never used twice: still zeroed */
  bootoff += (n + 15) & ~ (size_t) 15;
  return (p);
}

static
int
fi_isboot (
const void *        p)
{
  return (((const char *) p >= bootbuf) && ((const char *) p < bootbuf + sizeof (bootbuf)));
}

/* The environment is read at the first allocation made once it exists:
** under ASan the very first ones come before, and getenv () finds nothing.
*/

static
void
fi_env (void)
{
  const char *        s;

  if (environ == NULL)
    return;
  fi_envread = 1;
  fi_rank = ((s = getenv ("FI_RANK")) != NULL) ? atol (s) : -1;
  fi_log  = ((s = getenv ("FI_LOG"))  != NULL) ? atol (s) : 0;
  fi_from = getenv ("FI_FROM");
  fi_for  = getenv ("FI_FOR");
  fi_also = getenv ("FI_ALSO");
  if ((s = getenv ("LD_PRELOAD")) != NULL)
    strncpy (fi_preload, s, sizeof (fi_preload) - 1);
  if ((s = getenv ("FI_NTH")) != NULL)
    fi_nth = atol (s);
  if (getenv ("FI_ARM") != NULL)
    fi_armed = 1;
  if ((fi_log != 0) || (fi_for != NULL)) {        /* backtrace () allocates the first time it is called */
    void *              tab[4];

    fi_busy = 1;
    backtrace (tab, 4);
    fi_busy = 0;
  }
}

/* The routine that makes an allocation is the one that calls malloc (), or
** the one that calls the wrapper of the library that does: memAllocGroup ()
** and the like.
*/

static
void
fi_maker (
void *              retadr,
Dl_info *           infoptr)
{
  void *              tab[12];
  Dl_info             updat;
  int                 n;
  int                 i;

  if ((infoptr->dli_sname == NULL) ||
      ((strstr (infoptr->dli_sname, "memAllocGroup")  == NULL) && (strstr (infoptr->dli_sname, "memReallocGroup")  == NULL) &&
       (strstr (infoptr->dli_sname, "memAllocRecord") == NULL) && (strstr (infoptr->dli_sname, "memReallocRecord") == NULL)))
    return;
  fi_busy = 1;
  n = backtrace (tab, 12);
  fi_busy = 0;
  for (i = 0; i + 1 < n; i ++) {
    if (tab[i] == retadr) {
      if ((dladdr (tab[i + 1], &updat) != 0) && (updat.dli_sname != NULL))
        infoptr->dli_sname = updat.dli_sname;
      break;
    }
  }
}

/* Whether the allocations made from this file are counted. */

static
int
fi_counted (
const char *        name)
{
  Dl_info             self;
  const char *        base;

  if (name == NULL)
    return (0);
  base = ((base = strrchr (name, '/')) != NULL) ? base + 1 : name;
  if ((strncmp (base, "lib", 3) == 0) &&          /* A Scotch library */
      ((strstr (base, "scotch") != NULL) || (strstr (base, "esmumps") != NULL)))
    return (1);
  if ((fi_also != NULL) && (fi_also[0] != '\0') && (strstr (name, fi_also) != NULL))
    return (1);
  if ((fi_preload[0] != '\0') && (strstr (fi_preload, base) != NULL) && /* Another preloaded library */
      (dladdr ((void *) fi_counted, &self) != 0) && (self.dli_fname != NULL) && (strcmp (self.dli_fname, name) != 0))
    return (1);
  return (0);
}

/* Whether the allocation asked for by the routine that holds retadr must fail. */

static
int
fi_fail (
void *              retadr)
{
  Dl_info             info;
  const char *        callptr;

  if (fi_busy != 0)
    return (0);
  if (fi_envread == 0)
    fi_env ();
  if ((fi_armed == 0) || ((fi_nth < 0) && (fi_log == 0)))
    return (0);
  if ((fi_rank != -1) && (fi_rank != fi_myrank ()))
    return (0);
  if ((dladdr (retadr, &info) == 0) || (fi_counted (info.dli_fname) == 0))
    return (0);
  callptr = info.dli_sname;                       /* The routine that calls malloc ()... */
  if ((fi_log != 0) || (fi_for != NULL))
    fi_maker (retadr, &info);                     /* ... and the one it allocates for    */
  if ((fi_from != NULL) && (fi_from[0] != '\0') &&
      ((callptr == NULL) || (strstr (callptr, fi_from) == NULL)))
    return (0);
  if ((fi_for != NULL) && (fi_for[0] != '\0') &&
      ((info.dli_sname == NULL) || (strstr (info.dli_sname, fi_for) == NULL)))
    return (0);
  if (fi_log != 0) {
    if ((callptr != NULL) && (info.dli_sname != NULL) && (strcmp (callptr, info.dli_sname) != 0))
      fprintf (stderr, "fishim: rank %d: alloc #%ld from %s for %s\n", fi_myrank (), (long) fi_seen, callptr, info.dli_sname);
    else
      fprintf (stderr, "fishim: rank %d: alloc #%ld from %s\n", fi_myrank (), (long) fi_seen, (callptr != NULL) ? callptr : "?");
  }
  if (fi_seen ++ == fi_nth) {
    fprintf (stderr, "fishim: rank %d: failing allocation #%ld\n", fi_myrank (), (long) fi_nth);
    return (1);
  }
  return (0);
}

void *
malloc (
size_t              n)
{
  if (fi_init == 0) {
    if (fi_insetup != 0)
      return (fi_boot (n));
    fi_setup ();
  }
  if (fi_fail (__builtin_return_address (0)) != 0)
    return (NULL);
  return (real_malloc (n));
}

void *
calloc (
size_t              m,
size_t              n)
{
  if (fi_init == 0) {
    if (fi_insetup != 0)
      return (fi_boot (m * n));
    fi_setup ();
  }
  if (fi_fail (__builtin_return_address (0)) != 0)
    return (NULL);
  return (real_calloc (m, n));
}

void *
realloc (
void *              p,
size_t              n)
{
  if (fi_init == 0) {
    if (fi_insetup != 0)
      return (fi_boot (n));
    fi_setup ();
  }
  if (fi_fail (__builtin_return_address (0)) != 0)
    return (NULL);
  if (fi_isboot (p)) {                            /* A block of the set-up: its size is not kept */
    void *              q;

    if ((q = real_malloc (n)) != NULL)
      memcpy (q, p, (((size_t) (bootbuf + bootoff - (char *) p)) < n) ? (size_t) (bootbuf + bootoff - (char *) p) : n);
    return (q);
  }
  return (real_realloc (p, n));
}

void
free (
void *              p)
{
  if ((p == NULL) || fi_isboot (p))
    return;
  if (fi_init == 0) {
    if (fi_insetup != 0)
      return;
    fi_setup ();
  }
  real_free (p);
}
