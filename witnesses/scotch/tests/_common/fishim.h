/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Access to the allocation-failure shim (fishim.c) from a test program.
**  The shim is preloaded; its variables are weak here, so that the program
**  links and runs without it: fiLoaded () then says so, and the test
**  exits with 77.
**
**    if (fiLoaded () == 0)
**      exit (77);
**    for (nth = 0; ; nth ++) {                   // Every allocation of the call, in turn
**      fiArm (nth);
**      o = SCOTCH_something (...);
**      if (fiDisarm () == 0)                     // No allocation left to fail: done
**        break;
**      if (o == 0) ...                           // The failure must have been reported
**    }
*/

#ifndef FISHIM_H
#define FISHIM_H

extern volatile long fi_armed __attribute__ ((weak));
extern volatile long fi_seen  __attribute__ ((weak));
extern volatile long fi_nth   __attribute__ ((weak));

/* Whether the shim is loaded. */

static inline
int
fiLoaded (void)
{
  return (&fi_armed != 0);
}

/* From now on, the nth allocation (from 0) of the Scotch
** libraries fails. A negative nth keeps the one of FI_NTH.
*/

static inline
void
fiArm (
const long                  nth)
{
  if (nth >= 0)
    fi_nth = nth;
  fi_seen  = 0;
  fi_armed = 1;
}

/* Allocations no longer fail. Returns 1 if one
** was made to fail since fiArm (), 0 if not.
*/

static inline
int
fiDisarm (void)
{
  fi_armed = 0;
  return ((fi_nth >= 0) && (fi_seen > fi_nth));
}

#endif /* FISHIM_H */
