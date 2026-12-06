# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/scsi/leapraid: property tests for the LeapRAID SCSI driver.
#
# Include strategy: our own shim (shim/kshim.h; every <linux/...> and
# <scsi/...> header the driver includes is a stub of it), the driver's
# own headers straight from the checkout (-I$(KSRC)), and the functions
# under test pulled out of the kernel .c files AT BUILD TIME by
# extract.awk into gen/<test>.inc (gitignored build output, never
# committed).  Each test lists what it extracts in an extract-*.mk file:
#
#   EXTRACT_test_foo = leapraid_func.c:fn_a leapraid_func.c:fn_b
#
# (callees first: they are emitted in that order).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
KSRC      := $(KERNEL)/drivers/scsi/leapraid
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function \
             -Wno-unused-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KSRC)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
SHIMS      = $(wildcard shim/*.h shim/*/*.h)
EXTRACTS   = $(wildcard extract-*.mk)

include $(EXTRACTS)

all: $(TESTS)

gen/%.inc: $(CURDIR)/extract.awk $(EXTRACTS)
	@mkdir -p gen
	@{ echo '// SPDX-License-Identifier: GPL-2.0'; \
	   echo '/* Generated at build time from $(KSRC) by extract.awk; never committed.'; \
	   echo '** Modification notice: the functions below are extracted verbatim, one by one,'; \
	   echo '** from the LeapRAID driver (Copyright (C) 2026 LeapIO Tech Inc.). */'; \
	   for e in $(EXTRACT_$*); do f=$${e%%:*}; fn=$${e#*:}; \
	     echo "/* ---- $$f: $$fn ---- */"; \
	     awk -v fn="$$fn" -f $(CURDIR)/extract.awk "$(KSRC)/$$f" \
	       || { echo "extract failed: $$e" >&2; exit 1; }; \
	   done; } > $@.tmp && mv $@.tmp $@

$(TESTS): %: %.c gen/%.inc $(SHIMS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)

test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done

clean:
	rm -f $(TESTS)
	rm -rf gen

.SECONDARY:
.PHONY: all test clean
