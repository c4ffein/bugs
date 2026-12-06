# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# FlexCAN (drivers/net/can/flexcan), compiled from the checkout:
#   test_ethtool_*.c  #include flexcan-ethtool.c via shim/flexcan_eth_harness.h;
#                     kernel headers -> shim/ (flexcan_eshim.h)          [H02]
#   test_core_*.c     #include flexcan-core.c; kernel headers -> shim_core/ [H02.a]
# Each group gets its own shim directory first on the include path; flexcan.h
# (quote-included from the kernel dir) is the real one for both.
# No tools/include, no __KERNEL__.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
FLEXCAN   := $(KERNEL)/drivers/net/can/flexcan
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -fno-sanitize-recover=undefined -fwrapv -Wno-unused-function -Wno-unused-variable
CPPFLAGS  += -I$(REPO_ROOT) -I$(FLEXCAN)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
CORE_TESTS = $(filter test_core_%,$(TESTS))

SHIMDIR = $(CURDIR)/shim
$(CORE_TESTS): SHIMDIR = $(CURDIR)/shim_core

all: $(TESTS)
%: %.c
	$(CC) -I$(SHIMDIR) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
