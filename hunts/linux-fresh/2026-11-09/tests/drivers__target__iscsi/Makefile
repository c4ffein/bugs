# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
# drivers/target/iscsi.  Each test is one translation unit including the
# kernel file it tests by path (-I$(KERNEL)):
# iscsi_target_parameters.c (iscsi_params_harness.h) or
# iscsi_target_auth.c (iscsi_auth_harness.h).  Their local headers
# (iscsi_target_util.h, _parameters.h, _nego.h, _auth.h) are the kernel's
# own, found next to the .c; <linux/*.h>, <crypto/*.h>, <scsi/iscsi_proto.h>
# and <target/iscsi/iscsi_target_core.h> resolve to shim/; <linux/types.h>
# is the system's.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -Wno-pointer-sign
CPPFLAGS  += -I$(CURDIR) -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard *_harness.h) $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
