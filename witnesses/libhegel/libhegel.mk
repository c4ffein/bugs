# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Shared by the libhegel witness kits: each program needs hegel.h and the
# engine's shared object, nothing else.
#   HEGEL=<a checkout of hegeldev/hegel, after `cargo build --release -p hegeltest-c`>
# or, for a release's prebuilt library or a build kept elsewhere:
#   INCLUDE=<the directory of hegel.h> LIB=<the libhegel shared object>
INCLUDE ?= $(HEGEL)/libhegel/include
LIB     ?= $(HEGEL)/target/release/libhegel_c.so
CFLAGS  ?= -O1 -Wall -Wextra

%: %.c
	$(CC) $(CFLAGS) -o $@ $< -I$(INCLUDE) $(abspath $(LIB)) -Wl,-rpath,$(abspath $(dir $(LIB))) -lm
