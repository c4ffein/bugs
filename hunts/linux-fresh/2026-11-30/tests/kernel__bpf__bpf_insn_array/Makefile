# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# kernel/bpf/bpf_insn_array.c (Linux v7.4-rc2) under hegel-c.  The kernel file
# is compiled straight from the checkout: common.h includes it by name, found
# through -I$(KERNEL)/kernel/bpf.  Its one include, <linux/bpf.h>, resolves to
# shim/linux/bpf.h, which takes the uapi structures from the kernel's own
# tools/include/uapi/linux/bpf.h.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
# -Wno-pointer-sign as in the kernel's own build (u32 BTF id list, int * field).
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare \
             -Wno-pointer-sign
# tools/include/uapi comes last: it only supplies <linux/bpf_common.h>, which
# tools/include/uapi/linux/bpf.h includes (the pairing the kernel's tools use).
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include \
             -I$(KERNEL)/tools/include/uapi -I$(KERNEL)/kernel/bpf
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
