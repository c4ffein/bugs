# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/media/i2c/cvs: core.c includes icvs.h, which pulls the whole
# media/v4l2/i2c/acpi header stack, so the static helpers cannot be reached
# by #include-ing core.c.  cvs_repro.h therefore reproduces the four
# self-contained helpers (cvs_checksum, cvs_read_i2c, cvs_write_i2c,
# cvs_config_mipi, cvs_set_quirks) and their struct / quirk-table
# definitions VERBATIM from core.c + icvs.h (kept under their GPL-2.0 SPDX
# with a modification notice), over shim/kcvs.h.
#
# -fno-sanitize=alignment: cvs_config_mipi / cvs_checksum read u32s from a
# __packed struct member (conf sits at an unaligned offset in icvs_cmd and
# in the MIPI packet) - that is how the real driver runs on its x86 targets,
# benign there, so the alignment sanitizer is turned off to avoid a spurious
# red while address + the other UBSan checks stay on.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize=alignment \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
DEPS       = cvs_harness.h cvs_repro.h shim/kcvs.h

all: $(TESTS)
%: %.c $(DEPS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
