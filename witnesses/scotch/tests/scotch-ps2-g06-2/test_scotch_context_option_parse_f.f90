! SPDX-License-Identifier: MIT
! Copyright (c) 2026 c4ffein
!
! This test calls the Fortran interface of SCOTCH_contextOptionParse()
! and checks that a valid option string is accepted and sets the
! options it names, and that an invalid one is reported.

program test_scotch_context_option_parse
  use iso_c_binding
  implicit none
  interface
    subroutine exit_c(val) bind(c, name='exit')
      use, intrinsic :: iso_c_binding, only: c_int
      integer(c_int), value, intent(in) :: val
    end subroutine exit_c
  end interface

  include 'scotchf.h'

  doubleprecision         :: contdat(SCOTCH_CONTEXTDIM)
  integer(SCOTCH_NUMSIZE) :: deteval
  integer(SCOTCH_NUMSIZE) :: rafival
  integer                 :: ierr

  call scotchfcontextinit(contdat, ierr)
  if (ierr /= 0) then
    write(*,*) 'ERROR: cannot initialize context'
    call exit_c(1)
  end if

  call scotchfcontextoptionparse(contdat, 'u,r', ierr)
  if (ierr /= 0) then
    write(*,*) 'ERROR: option string "u,r" not accepted'
    call exit_c(1)
  end if
  call scotchfcontextoptiongetnum(contdat, SCOTCH_OPTIONNUMDETERMINISTIC, deteval, ierr)
  call scotchfcontextoptiongetnum(contdat, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, rafival, ierr)
  if ((deteval /= 0) .or. (rafival /= 0)) then
    write(*,*) 'ERROR: after "u,r", deterministic =', deteval, ', fixed seed =', rafival
    call exit_c(1)
  end if

  call scotchfcontextoptionparse(contdat, 'd', ierr)
  if (ierr /= 0) then
    write(*,*) 'ERROR: option string "d" not accepted'
    call exit_c(1)
  end if
  call scotchfcontextoptiongetnum(contdat, SCOTCH_OPTIONNUMDETERMINISTIC, deteval, ierr)
  call scotchfcontextoptiongetnum(contdat, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, rafival, ierr)
  if ((deteval /= 1) .or. (rafival /= 1)) then
    write(*,*) 'ERROR: after "d", deterministic =', deteval, ', fixed seed =', rafival
    call exit_c(1)
  end if

  call scotchfcontextoptionparse(contdat, 'x', ierr)
  if (ierr == 0) then
    write(*,*) 'ERROR: invalid option string "x" accepted'
    call exit_c(1)
  end if

  call scotchfcontextexit(contdat)

  call exit_c(0)
end program test_scotch_context_option_parse
