# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# fs/afs/addr_list.c against hegel-c.  Two things differ from the template:
#
#   ksrc/addr_list.c   a SYMLINK to the kernel file, made at build time.  The
#                      kernel file says #include "internal.h", and a quoted
#                      include looks in the directory of the including file
#                      first: included from the checkout it would pull in the
#                      real fs/afs/internal.h (1900 lines of VFS, netfs and
#                      rxrpc types).  GCC takes that directory from the path
#                      the file was opened by, not from where a symlink leads,
#                      so through ksrc/ the include falls to shim/internal.h.
#   ksrc/inet_pton.inc in4_pton() and in6_pton(), cut out of net/core/utils.c
#                      at build time (the rest of that file needs sk_buff,
#                      net devices and checksums).  A build product: ksrc/ is
#                      in .gitignore and removed by `make clean`; no kernel
#                      text is kept in this repo.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
KSRC       = ksrc/addr_list.c ksrc/inet_pton.inc

all: $(TESTS)
%: %.c $(wildcard shim/*.h shim/*/*.h *.h) | $(KSRC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)

ksrc/addr_list.c:
	mkdir -p ksrc
	test -f $(KERNEL)/fs/afs/addr_list.c
	ln -sfn $(KERNEL)/fs/afs/addr_list.c $@

# From the first IN6PTON_ constant to the end of in6_pton(): xdigit2bin(),
# in4_pton(), in6_pton() and nothing else (lines 76-300 at v7.4-rc2).
ksrc/inet_pton.inc: $(KERNEL)/net/core/utils.c
	mkdir -p ksrc
	sed -n '/^#define IN6PTON_XDIGIT/,/^EXPORT_SYMBOL(in6_pton);/p' $< > $@
	grep -q '^int in4_pton' $@ && grep -q '^int in6_pton' $@ || { rm -f $@; exit 1; }

test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
	rm -rf ksrc
.PHONY: all test clean
