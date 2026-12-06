# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# lib/crypto/mpi/mpih-div.c (Linux v7.4-rc2): mpihelp_mod_1, mpihelp_divmod_1,
# mpihelp_divrem.  Each test includes the kernel .c files through common.h, so
# the kernel code is built with the sanitizers below.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
# shim/ first (linux/mpi.h, linux/count_zeros.h, linux/scatterlist.h,
# linux/slab.h), then tools/include.  The kernel's lib/crypto/mpi comes last
# and only holds the .c files and their three private headers (mpi-internal.h,
# mpi-inline.h, longlong.h).  $(KERNEL)/include is NOT on the path: the one
# header needed from it, linux/mpi.h, is forwarded by shim/linux/mpi.h through
# KERNEL_LINUX_MPI_H.
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include \
             -I$(KERNEL)/lib/crypto/mpi \
             -DKERNEL_LINUX_MPI_H='"$(KERNEL)/include/linux/mpi.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard shim/*.h shim/*/*.h *.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
