# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/media/pci/saa7164: the test files #include the driver's .c files
# straight from the kernel checkout (KSRC on the include path); the driver's
# own saa7164.h / -reg.h / -types.h compile unchanged, and every
# <linux/...> / <media/...> header they name resolves to shim/ (no kernel
# include/ or tools/include on the path).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
KSRC      := $(KERNEL)/drivers/media/pci/saa7164
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KSRC)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

HDRS       = $(wildcard *.h) $(wildcard shim/*.h)
# saa7164.h has no include guard, so each test includes one driver .c;
# the api tests also link saa7164-cards.c (board tables) as an object.
CARDS_OBJ  = saa7164-cards.o

all: $(TESTS)
$(CARDS_OBJ): $(KSRC)/saa7164-cards.c $(HDRS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<
test_api_%: test_api_%.c $(CARDS_OBJ) $(HDRS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(CARDS_OBJ) $(LDLIBS)
%: %.c $(HDRS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS) $(CARDS_OBJ)
.PHONY: all test clean
