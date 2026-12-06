# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/media/test-drivers/visl: each test #includes one visl .c file
# (visl-dec.c, visl-video.c or visl-debugfs.c) straight from the checkout.
# Include order: our shim/ first (kernel-internal headers), then the
# checkout's uapi headers (videodev2.h, v4l2-controls.h used as they are),
# then the visl directory, then the repo root for hegel_c.h.
# __KERNEL__ stays undefined so the uapi headers take their userspace side.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
VISL      := $(KERNEL)/drivers/media/test-drivers/visl
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -std=gnu11 -Wno-pointer-sign -Wno-format -Wno-format-security \
             -Wno-error=incompatible-pointer-types -Wno-error=int-conversion \
             -Wno-error=implicit-function-declaration \
             -fno-strict-overflow -fno-sanitize-recover=undefined
CPPFLAGS  += -I$(CURDIR)/shim -I$(KERNEL)/include/uapi -I$(VISL) -I$(CURDIR) -I$(REPO_ROOT)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
HDRS       = $(wildcard *.h shim/*.h shim/*/*.h shim/*/*/*.h)

all: $(TESTS)
%: %.c $(HDRS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
