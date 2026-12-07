/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  A caller of SCOTCH_graphMapViewRaw() that relies on "scotch.h" for
**  its declaration, as a user of the library does. It is only compiled
**  (check.sh), with implicit declarations of functions being errors.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
viewRaw (
const SCOTCH_Graph * const    grafptr,
const SCOTCH_Mapping * const  mappptr,
FILE * const                  stream)
{
  return (VIEWROUTINE (grafptr, mappptr, stream));
}
