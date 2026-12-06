# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/gpu/drm/amd/display/modules/freesync: freesync.c is #included from
# the checkout by fs_harness.h.  Its "dm_services.h" / "dc.h" /
# "core_types.h" are our shims (shim/, first on the path); the REAL
# modules/inc/mod_freesync.h (+ mod_shared.h) and include/signal_types.h come
# from the checkout through -idirafter, after the shims and system headers.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
AMD        = $(KERNEL)/drivers/gpu/drm/amd/display
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) \
             -idirafter $(AMD)/modules/inc -idirafter $(AMD)/include \
             -idirafter $(AMD)/modules/freesync
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard *.h) $(wildcard shim/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
