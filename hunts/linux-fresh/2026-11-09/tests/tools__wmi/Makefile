# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# tools/wmi/dell-smbios-example.c is #included by each test after
# shim/wmi_fake.h has redirected fopen/open/ioctl/close/printf/sprintf to an
# in-memory fake of the sysfs token files and the /dev/wmi/dell-smbios node.
# linux/wmi.h comes from the kernel's uapi tree, as upstream's own Makefile does.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -Wno-unused-result
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL)/tools/wmi -I$(KERNEL)/include/uapi \
             -D__EXPORTED_HEADERS__
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

# main()'s `buffer` is read uninitialized on its error paths: give every
# automatic variable a non-zero pattern so that read is deterministic.
test_main_error_paths: CFLAGS += -ftrivial-auto-var-init=pattern

all: $(TESTS)
%: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
