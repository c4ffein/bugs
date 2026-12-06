# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/perf/amlogic: h24_ddr.h #includes meson_ddr_pmu_core.c and
# meson_g12_ddr_pmu.c from the checkout on top of shim/ (every <linux/*.h>
# they use is a stand-in).  The real include/soc/amlogic/meson_ddr_pmu.h is
# found through -idirafter $(KERNEL)/include (after the system headers).
# UBSan does not recover here: an undefined shift is a failing case.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -Wno-unused-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -idirafter $(KERNEL) -idirafter $(KERNEL)/include \
             -D_GNU_SOURCE
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c h24_ddr.h shim/h24_kshim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
