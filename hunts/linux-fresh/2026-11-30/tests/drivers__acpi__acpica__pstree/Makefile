# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
ACPICA     = $(KERNEL)/drivers/acpi/acpica
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare

# ACPICA is built here the way the kernel's own userspace ACPI tools build it
# (tools/power/acpi): no __KERNEL__, so <acpi/platform/aclinux.h> takes its
# user-space branch and needs nothing but libc headers.
#
# ACPICA sources say #include <acpi/acpi.h>.  tools/power/acpi/Makefile.rules
# gets that without the kernel's include/ on the path by copying include/acpi
# into a private include directory; kinc/acpi is a symlink that does the same
# without a copy (made at build time, removed by clean).
#
# -I$(ACPICA) is where common.h finds pstree.c, psopinfo.c, psopcode.c and
# the ACPICA-internal headers (accommon.h, acparser.h, amlcode.h, ...).
# $(KERNEL)/tools/include is left out on purpose: nothing here includes a
# <linux/...> header, and ACPICA's user-space build defines u8..u64 itself.
KINC       = kinc
CPPFLAGS  += -I$(CURDIR) -I$(REPO_ROOT) -I$(CURDIR)/$(KINC) -I$(ACPICA)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
$(KINC)/acpi:
	mkdir -p $(KINC)
	ln -sfn $(KERNEL)/include/acpi $(KINC)/acpi
%: %.c $(wildcard *.h) | $(KINC)/acpi
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
	rm -f $(KINC)/acpi
	-rmdir $(KINC) 2>/dev/null
.PHONY: all test clean
