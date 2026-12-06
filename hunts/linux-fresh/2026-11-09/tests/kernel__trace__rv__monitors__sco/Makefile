# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# kernel/trace/rv/monitors/sco: each test #includes sco_harness.h, which
# #includes sco.c straight from the kernel checkout (path in KSCO_C).  The
# kernel headers sco.c reaches are shimmed in shim/; the RV headers that
# carry the logic (linux/rv.h, rv/da_monitor.h, rv/automata.h, rv/kunit.h,
# rv/instrumentation.h) are forwarded by shim/ to the real files via the
# K* macros below.  tools/include is deliberately not on the path.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -D__KERNEL__=0
KDEFS      = -DKSCO_C='"$(KERNEL)/kernel/trace/rv/monitors/sco/sco.c"' \
             -DKSCO_DOT='"$(KERNEL)/tools/verification/models/sched/sco.dot"' \
             -DKLINUX_RV='"$(KERNEL)/include/linux/rv.h"' \
             -DKRV_DA_MONITOR='"$(KERNEL)/include/rv/da_monitor.h"' \
             -DKRV_AUTOMATA='"$(KERNEL)/include/rv/automata.h"' \
             -DKRV_KUNIT='"$(KERNEL)/include/rv/kunit.h"' \
             -DKRV_INSTRUMENTATION='"$(KERNEL)/include/rv/instrumentation.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c sco_harness.h $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h)
	$(CC) $(CPPFLAGS) $(KDEFS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
