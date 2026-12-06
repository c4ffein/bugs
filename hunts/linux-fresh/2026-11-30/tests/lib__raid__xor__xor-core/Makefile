# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# Tests of lib/raid/xor/xor-core.c (Linux v7.4-rc2).  Each test includes the
# kernel source straight from the checkout through common.h; nothing is
# copied.  Every <linux/...> header the kernel files ask for is in shim/, so
# neither the kernel's include/ nor tools/include/ is on the path.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
# shim/ first (the stand-in headers and the test's xor_arch.h), then the
# kernel directory the sources and xor_impl.h are read from.
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/lib/raid/xor
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
# The x86 test alone also sees shim-x86/ (stand-ins for <asm/cpufeature.h>,
# <asm/fpu/api.h>, <linux/compiler.h>, <linux/types.h>), searched last.
test_x86_gen_matches_reference: CPPFLAGS += -I$(CURDIR)/shim-x86
%: %.c $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h shim-x86/*.h shim-x86/*/*.h shim-x86/*/*/*.h *.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
