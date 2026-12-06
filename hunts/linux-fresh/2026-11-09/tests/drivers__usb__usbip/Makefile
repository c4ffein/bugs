# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/usb/usbip.  Tests are named test_<part>_<what>.c; each part has its
# own shim directory shim/<part>/ (common = usbip_common.c + usbip_event.c,
# stub = the host side stub_*.c, vhci = vhci_*.c, vudc = vudc_*.c), and only
# that one is on the include path.  Tests #include the kernel .c files from
# $(KERNEL)/drivers/usb/usbip (on -I), whose own "usbip_common.h", "stub.h",
# "vhci.h", "vudc.h" are used as they are.  KHDR_* name self-contained kernel
# headers a shim may #include from the checkout.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -fwrapv -fno-strict-aliasing
CPPFLAGS  += -I$(REPO_ROOT) -I$(KERNEL)/drivers/usb/usbip -D__KERNEL__=0 \
             -DKHDR_UAPI_USBIP='"$(KERNEL)/include/uapi/linux/usbip.h"' \
             -DKHDR_UAPI_CH9='"$(KERNEL)/include/uapi/linux/usb/ch9.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
part       = $(word 2,$(subst _, ,$(notdir $(1))))

all: $(TESTS)
%: %.c
	$(CC) -I$(CURDIR)/shim/$(call part,$@) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
