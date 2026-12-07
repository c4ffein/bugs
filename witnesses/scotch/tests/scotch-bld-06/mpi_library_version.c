/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This program prints the version string of the MPI library, as
**  CMake's FindMPI module gets it for MPI_C_LIBRARY_VERSION_STRING
**  when MPI_DETERMINE_LIBRARY_VERSION is set.
*/

#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>

int
main (void)
{
  char                versptr[MPI_MAX_LIBRARY_VERSION_STRING];
  int                 verslen;

  if (MPI_Get_library_version (versptr, &verslen) != MPI_SUCCESS)
    exit (EXIT_FAILURE);

  puts (versptr);

  exit (EXIT_SUCCESS);
}
