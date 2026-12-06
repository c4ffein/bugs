# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# tools/testing/selftests/mount: userspace programs, so system headers only
# (no tools/include); each test #includes one selftest .c after
# shim/mount_prelude.h, which renames its main() and turns die()'s exit()
# into a longjmp.  test_write_file_* use real temp files under /tmp.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
DEPS       = $(wildcard shim/*.h) $(wildcard $(KERNEL)/tools/testing/selftests/mount/*.c)

all: $(TESTS)
%: %.c $(DEPS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
