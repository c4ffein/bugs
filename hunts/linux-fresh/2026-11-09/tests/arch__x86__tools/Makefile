# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# arch/x86/tools: host programs (relocs, vdso2c, insn_sanity,
# insn_decoder_test) -- already userspace C.  Each test #includes the tool's
# own .c from the checkout (main renamed, die()/exit() caught), with the
# include paths the kernel's arch/x86/tools/Makefile gives that tool:
#   test_relocs*  relocs_64.c / relocs_32.c (which #include relocs.c)
#   test_vdso2c*  vdso2c.c (which #includes vdso2c.h twice)
#   test_insn*    insn_sanity.c / insn_decoder_test.c (which #include the
#                 decoder, tools/arch/x86/lib/{inat,insn}.c); inat-tables.c
#                 is generated into gen/ with the module's own
#                 gen-insn-attr-x86.awk, as arch/x86/lib/Makefile does.
# No -D__KERNEL__: these are hostprogs.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
AWK       ?= awk
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR) -I$(REPO_ROOT)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

KTOOLS     = -I$(KERNEL)/arch/x86/tools -I$(KERNEL)/tools/include
KUAPI      = -I$(KERNEL)/include/uapi -I$(KERNEL)/arch/x86/include/uapi
KINSN      = -I$(CURDIR)/gen -I$(KERNEL)/tools/arch/x86/lib -I$(KERNEL)/tools/arch/x86/include

test_relocs%: CPPFLAGS += $(KTOOLS)
test_vdso2c%: CPPFLAGS += $(KTOOLS) $(KUAPI)
test_insn%:   CPPFLAGS += $(KINSN) $(KTOOLS) $(KUAPI)

all: $(TESTS)

gen/inat-tables.c: $(KERNEL)/arch/x86/tools/gen-insn-attr-x86.awk $(KERNEL)/arch/x86/lib/x86-opcode-map.txt
	@mkdir -p gen
	$(AWK) -f $(KERNEL)/arch/x86/tools/gen-insn-attr-x86.awk \
	  $(KERNEL)/arch/x86/lib/x86-opcode-map.txt > $@.tmp && mv $@.tmp $@

$(filter test_insn%,$(TESTS)): gen/inat-tables.c

%: %.c $(wildcard *.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
	rm -rf gen
.PHONY: all test clean
