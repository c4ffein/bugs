# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/crypto/hisilicon/hpre.  Two families of tests, two shim trees:
#   test_main_*.c  hpre_main.c   (H07.a) against shim_main/ (+ tools/include)
#   test_hpre_*.c  hpre_crypto.c (H07)   against shim/ (hpre_kshim.h); no tools/include,
#                  the kernel files are #included through -I$(KERNEL) by hpre_harness.h.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-pointer-sign \
             -Wno-unused-function -Wno-unused-variable
MAIN_CPPFLAGS = -I$(CURDIR)/shim_main -I$(REPO_ROOT) -I$(KERNEL)/tools/include \
                -I$(CURDIR) -I$(KERNEL) -D__KERNEL__=0
HPRE_CPPFLAGS = -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(CURDIR) -I$(KERNEL) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
MAIN_DEPS  = $(wildcard main_*.h) $(wildcard shim_main/*.h shim_main/*/*.h)
HPRE_DEPS  = hpre_harness.h hpre_rsa_gen.h $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h)

all: $(TESTS)

# test_main_% first: with GNU make >= 3.82 the shorter stem wins anyway.
test_main_%: test_main_%.c $(MAIN_DEPS)
	$(CC) $(MAIN_CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test_hpre_%: test_hpre_%.c $(HPRE_DEPS)
	$(CC) $(HPRE_CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)

test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
