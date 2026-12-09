# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# mosh's terminal emulator against other emulators.  The code under test is
# src/terminal/ of a pinned mosh checkout (pins/<pin>.conf, materialised by
# hegel-c's scripts/pin-worktree.sh — no mosh source is committed here), compiled here
# with a stub config.h: bytes in, screen out, no network.  A test passes or
# fails against its oracle, xterm (test_*_vs_xterm) or tmux (test_*_vs_tmux);
# the other one, libvterm, Alacritty and Ghostty are advisory (term.h,
# term_check.h).
#
#   make test-pin PIN=x [STATE=buggy|fixed]   one pin: buggy must fail, fixed pass
#   make test-pins                            every pin, every state
#   make explore [STATE=fixed|buggy] [ORACLE=xterm|tmux]
#                                             every family, every distinct
#                                             difference reported; never fails
#   make refs                                 fetch the references that can be
#                                             fetched without root
#
# The test binaries link mosh (GPL-3.0-or-later): local artefacts, gitignored.

# hegel-c (the library, the engine and the pin scripts) is a checkout next to
# this repository; HEGEL_C=<path> for another place.  Everything fetched or
# checked out lands under the gitignored hunts/.cache/.
HUNTS       = $(abspath ..)
HEGEL_C    ?= $(abspath $(HUNTS)/../../hegel-c)
CACHE       = $(HUNTS)/.cache
HEGEL_C_LIB = $(HEGEL_C)/build
TERMS       = $(CACHE)/terminals
WORKTREE    = PIN_PROJECT_DIR=$(CURDIR) PIN_CACHE_ROOT=$(CACHE) $(HEGEL_C)/scripts/pin-worktree.sh mosh
PINRUN      = $(HEGEL_C)/scripts/pin-run.sh
# The test binaries find the engine wherever they are run from.
export HEGEL_LIBHEGEL_PATH ?= $(HEGEL_C_LIB)/libhegel.so
export TERMINALS_DIR = $(TERMS)
PINS        = $(basename $(notdir $(wildcard pins/*.conf)))
PIN        ?=
STATE      ?=

# The mosh checkout.  Default: the latest release (the buggy state of the
# wrap pin).  Resolved once, and only by the rules that compile mosh.
MOSH ?= $(eval MOSH := $$(shell $(WORKTREE) wrap_unknown_sequence))$(MOSH)

# ---- references ----------------------------------------------------------
# The oracles, tmux and xterm (with Xvfb, the X server it draws on): what
# ref_debian.fetch.sh unpacked, else the system's.
HEGEL_TMUX  ?= $(if $(wildcard $(TERMS)/tmux.sh),$(TERMS)/tmux.sh,tmux)
HEGEL_XTERM ?= $(if $(wildcard $(TERMS)/xterm.sh),$(TERMS)/xterm.sh,xterm)
HEGEL_XVFB  ?= $(if $(wildcard $(TERMS)/xvfb.sh),$(TERMS)/xvfb.sh,Xvfb)
export HEGEL_TMUX HEGEL_XTERM HEGEL_XVFB
HAVE_XTERM  := $(shell $(HEGEL_XTERM) -version >/dev/null 2>&1 && command -v $(HEGEL_XVFB) >/dev/null 2>&1 && echo yes)

# Advisory references: each is used when it is there.  REFS= turns them off.
DEB_PFX = $(TERMS)/debian/usr
ifneq ($(wildcard $(DEB_PFX)/include/vterm.h),)
  VTERM_CFLAGS = -I$(DEB_PFX)/include
  VTERM_LIBS   = $(DEB_PFX)/lib/x86_64-linux-gnu/libvterm.a
else ifneq ($(wildcard /usr/include/vterm.h),)
  VTERM_CFLAGS =
  VTERM_LIBS   = -lvterm
endif
CARGO         ?= $(shell command -v cargo 2>/dev/null)
ALACRITTY_LIB  = build/alacritty/release/libref_alacritty.a
# libghostty-vt: the prefix ref_ghostty.fetch.sh installs, ghostty-vt@<sha12>.
GHOSTTY_PFX   ?= $(firstword $(wildcard $(TERMS)/ghostty-vt@*))

REFS ?= $(if $(VTERM_LIBS),vterm) $(if $(CARGO),alacritty) \
        $(if $(wildcard $(GHOSTTY_PFX)/lib/libghostty-vt.a),ghostty)

REF_DEFS =
REF_OBJS =
REF_LIBS =
ifneq ($(filter vterm,$(REFS)),)
  REF_DEFS += -DTERM_HAVE_VTERM
  REF_OBJS += build/ref_vterm.o
  REF_LIBS += $(VTERM_LIBS)
endif
ifneq ($(filter alacritty,$(REFS)),)
  REF_DEFS += -DTERM_HAVE_ALACRITTY
  REF_OBJS += $(ALACRITTY_LIB)
  REF_LIBS += -lgcc_s -lutil -lrt
endif
ifneq ($(filter ghostty,$(REFS)),)
  REF_DEFS += -DTERM_HAVE_GHOSTTY
  REF_OBJS += build/ref_ghostty.o
  REF_LIBS += $(GHOSTTY_PFX)/lib/libghostty-vt.a
endif

# ---- build ---------------------------------------------------------------
CC       = gcc
CXX      = g++
CFLAGS   = -O2 -g -Wall -Wextra -I. -I$(HEGEL_C) $(REF_DEFS)
# mosh's own sources: its warnings are not ours to read.
MOSH_CXXFLAGS = -O2 -g -w -Imosh-config -I$(MOSH) -I$(MOSH)/src/terminal -I$(MOSH)/src/util
LDLIBS   = $(REF_LIBS) -L$(HEGEL_C_LIB) -lhegel_c -lpthread -lm -ldl

MOSH_SRCS = parser parseraction parserstate terminal terminaldispatcher terminalfunctions \
            terminalframebuffer terminaluserinput
MOSH_OBJS = $(patsubst %,build/mosh/%.o,$(MOSH_SRCS)) build/mosh/mosh_adapter.o

TESTS   = $(basename $(wildcard test_*_vs_tmux.c test_*_vs_xterm.c))
HEADERS = term.h term_gen.h term_check.h
ORACLE_OBJS = build/ref_tmux.o build/ref_xterm.o

.PHONY: FORCE help all clean list refs check-tmux check-xterm hegel-c-lib check-license \
        test-pin test-pins fetch-pins explore screens test-loop

help:
	@echo "hunts/terminals Makefile  (hegel-c: $(HEGEL_C))"
	@echo ""
	@echo "  list              List pins"
	@echo "  test-pin PIN=x [STATE=buggy|fixed]"
	@echo "                    Check out mosh at pin x's state, build the pin's tests"
	@echo "                    against it and run them: buggy must fail, fixed pass"
	@echo "  test-pins         test-pin for every pin and state"
	@echo "  fetch-pins        Fetch every pin's checkouts (then works offline)"
	@echo "  explore [STATE=fixed|buggy] [ORACLE=xterm|tmux]"
	@echo "                    Run every family against the wrap pin's state (default"
	@echo "                    fixed) and print every distinct difference; never fails."
	@echo "                    Oracle: xterm when it is there, else tmux"
	@echo "  screens SIZE=<columns>x<rows> BYTES='<printf argument>' [STATE=fixed|buggy]"
	@echo "                    What mosh and every reference show for one byte stream, as"
	@echo "                    the [[comparison]] of a bug record (each program with its version)"
	@echo "  test-loop         Repeat the pins' tests on their fixed state until one fails"
	@echo "  refs              Fetch tmux, libvterm, xterm + Xvfb (Debian packages) and"
	@echo "                    Ghostty's libghostty-vt into hunts/.cache/terminals/"
	@echo "  check-license     Verify SPDX headers"
	@echo "  clean             Remove test binaries and objects"
	@echo ""
	@echo "Pins:       $(PINS)"
	@echo "Tests:      $(TESTS)"
	@echo "tmux:       $(HEGEL_TMUX)"
	@echo "xterm:      $(if $(HAVE_XTERM),$(HEGEL_XTERM) on $(HEGEL_XVFB),not found (make refs))"
	@echo "Advisory:   $(if $(strip $(REFS)),$(strip $(REFS)),none)  (REFS=... to choose)"

all: hegel-c-lib $(TESTS)

# libhegel_c.a is hegel-c's: asked on every run, relinked against only when
# it changed.
hegel-c-lib: $(HEGEL_C_LIB)/libhegel_c.a

$(HEGEL_C_LIB)/libhegel_c.a: FORCE
	@[ -f $(HEGEL_C)/hegel_c.h ] || { \
		echo "no hegel-c checkout at $(HEGEL_C): clone c4ffein/hegel-c there, or set HEGEL_C" >&2; exit 1; }
	@$(MAKE) --no-print-directory -C $(HEGEL_C) lib libhegel

FORCE:

check-tmux:
	@$(HEGEL_TMUX) -V >/dev/null 2>&1 || { \
		echo "tmux not found ($(HEGEL_TMUX)): install it, or 'make refs', or set HEGEL_TMUX" >&2; exit 1; }

check-xterm:
	@[ -n "$(HAVE_XTERM)" ] || { \
		echo "xterm or Xvfb not found ($(HEGEL_XTERM), $(HEGEL_XVFB)): install xterm and xvfb," \
		     "or 'make refs', or set HEGEL_XTERM / HEGEL_XVFB" >&2; exit 1; }

# mosh objects belong to one checkout: when MOSH changes, they go.
build/mosh/.from: FORCE
	@mkdir -p build/mosh
	@[ -n "$(MOSH)" ] || { echo "cannot check out mosh — see the pin-worktree error above" >&2; exit 1; }
	@[ "$$(cat $@ 2>/dev/null)" = "$(MOSH)" ] || { rm -f build/mosh/*.o; echo "$(MOSH)" > $@; }

$(patsubst %,build/mosh/%.o,$(MOSH_SRCS)): build/mosh/%.o: build/mosh/.from
	$(CXX) $(MOSH_CXXFLAGS) -c $(MOSH)/src/terminal/$*.cc -o $@

build/mosh/mosh_adapter.o: mosh_adapter.cc term.h mosh-config/config.h build/mosh/.from
	$(CXX) $(MOSH_CXXFLAGS) -Wall -Wextra -I. -c $< -o $@

build/tmux_feed: tmux_feed.c
	@mkdir -p build
	$(CC) -O2 -Wall -Wextra -o $@ $<

build/ref_tmux.o: ref_tmux.c term.h build/tmux_feed
	$(CC) $(CFLAGS) -DTERM_TMUX_FEED='"$(CURDIR)/build/tmux_feed"' -c $< -o $@

build/xterm_feed: xterm_feed.c
	@mkdir -p build
	$(CC) -O2 -Wall -Wextra -o $@ $<

build/ref_xterm.o: ref_xterm.c term.h build/xterm_feed
	$(CC) $(CFLAGS) -DTERM_XTERM_FEED='"$(CURDIR)/build/xterm_feed"' -c $< -o $@

build/ref_vterm.o: ref_vterm.c term.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(VTERM_CFLAGS) -c $< -o $@

build/ref_ghostty.o: ref_ghostty.c term.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DGHOSTTY_STATIC -I$(GHOSTTY_PFX)/include -c $< -o $@

# cargo decides whether anything is stale (~0.1 s when not).
$(ALACRITTY_LIB): FORCE
	@$(CARGO) build --quiet --release --locked --manifest-path ref_alacritty/Cargo.toml \
		--target-dir build/alacritty

build/%.o: %.c $(HEADERS) $(HEGEL_C)/hegel_c.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

$(TESTS): %: build/%.o $(MOSH_OBJS) $(ORACLE_OBJS) $(REF_OBJS) $(HEGEL_C_LIB)/libhegel_c.a
	$(CXX) -o $@ build/$*.o $(MOSH_OBJS) $(ORACLE_OBJS) $(REF_OBJS) $(LDLIBS)

refs:
	@sh ref_debian.fetch.sh
	@sh ref_ghostty.fetch.sh

list:
	@$(WORKTREE) --list

# ---- pins ----------------------------------------------------------------
# A test without its oracle exits 2, which a red pin would take for the bug:
# refuse to run instead.
test-pin: hegel-c-lib
	@[ -n "$(PIN)" ] || { echo "usage: make test-pin PIN=<pin> [STATE=buggy|fixed]  (pins: $(PINS))" >&2; exit 2; }
	@set -e; . pins/$(PIN).conf; \
	case " $$PIN_TESTS" in *_vs_tmux*) $(MAKE) --no-print-directory check-tmux;; esac; \
	case " $$PIN_TESTS" in *_vs_xterm*) $(MAKE) --no-print-directory check-xterm;; esac; \
	state="$(STATE)"; \
	[ -n "$$state" ] || state=$$($(WORKTREE) $(PIN) --states | head -1 | cut -d' ' -f1); \
	expect=$$($(WORKTREE) $(PIN) --states | awk -v s="$$state" '$$1 == s { print $$2 }'); \
	dir=$$($(WORKTREE) $(PIN) --state $$state); \
	echo ""; echo "==== Pin $(PIN) [$$state, expect $$expect] ===="; \
	mkdir -p build; log=build/build-pin.log; \
	$(MAKE) --no-print-directory MOSH=$$dir $$PIN_TESTS >$$log 2>&1 || \
		{ echo "  build failed (hunts/terminals/$$log):"; grep -E "error|\*\*\*" $$log | head -20; exit 1; }; \
	bins=""; for t in $$PIN_TESTS; do bins="$$bins $(CURDIR)/$$t"; done; \
	PIN_RUN_ENV="$${PIN_ENV:-}" $(PINRUN) $$expect $$bins

test-pins:
	@errors=0; \
	for p in $(PINS); do for s in $$($(WORKTREE) $$p --states | cut -d' ' -f1); do \
		$(MAKE) --no-print-directory test-pin PIN=$$p STATE=$$s || errors=$$((errors + 1)); \
	done; done; \
	echo ""; echo "==== Pins: $$errors failing (pin, state) pair(s) ===="; \
	[ $$errors -eq 0 ]

fetch-pins:
	@for p in $(PINS); do for s in $$($(WORKTREE) $$p --states | cut -d' ' -f1); do \
		$(WORKTREE) $$p --state $$s >/dev/null || exit 1; \
	done; done; echo "all pins fetched"

# ---- exploration ---------------------------------------------------------
# Every family, every distinct difference, on the wrap pin's fixed state by
# default: with that bug out of the way, what is left is something else (a
# quirk of the oracle, a choice emulators make differently, or another mosh
# bug — the advisory lines in each report say which way it leans).  Judged by
# xterm when it is there, the terminal mosh models itself on; ORACLE=tmux for
# tmux.  Informative: the exit status is always 0.
# 8000 cases a family: 33 kinds share the budget and a difference may need
# one token of one kind in one cursor state.  At the tests' own 400, which
# kinds a run reaches changes from run to run; at 2000, about one seed in
# eight still missed a difference that every seed finds at 8000.
EXPLORE_STATE = $(if $(STATE),$(STATE),fixed)
EXPLORE_CASES ?= 8000
ORACLE        ?= $(if $(HAVE_XTERM),xterm,tmux)
EXPLORE_TESTS  = $(filter %_vs_$(ORACLE),$(TESTS))
explore: hegel-c-lib check-$(ORACLE)
	@set -e; mkdir -p build; dir=$$($(WORKTREE) wrap_unknown_sequence --state $(EXPLORE_STATE)); \
	$(MAKE) --no-print-directory MOSH=$$dir $(EXPLORE_TESTS) >build/build-explore.log 2>&1 || \
		{ echo "build failed (hunts/terminals/build/build-explore.log)"; exit 1; }; \
	for t in $(EXPLORE_TESTS); do \
		echo ""; echo "==== $$t [mosh: $(EXPLORE_STATE)] ===="; \
		HEGEL_REPORT_MULTIPLE_FAILURES=1 HEGEL_TEST_CASES=$(EXPLORE_CASES) timeout 1800 $(CURDIR)/$$t 2>&1 || true; \
	done

# ---- screens -------------------------------------------------------------
# One byte stream on every emulator: the evidence of a difference, printed as
# the [[comparison]] table of a bug record (PLAN.md, 3.3), each program named
# with its version.  It is read, then pasted: nothing here writes data/.
# The stream is the printf line of a report; write a dollar sign as \044.
#   make screens SIZE=2x2 BYTES='\033[1;1Haa\0337a'
# mosh is the wrap pin's fixed state unless STATE=buggy (the release as it is).
SCREENS_STATE = $(if $(STATE),$(STATE),fixed)
build/screens.o: screens.c term.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/screens: build/screens.o $(MOSH_OBJS) $(ORACLE_OBJS) $(REF_OBJS)
	$(CXX) -o $@ build/screens.o $(MOSH_OBJS) $(ORACLE_OBJS) $(REF_OBJS) $(REF_LIBS) -lpthread -lm -ldl

screens:
	@[ -n "$(SIZE)" ] && [ -n '$(BYTES)' ] || { \
		echo "usage: make screens SIZE=<columns>x<rows> BYTES='<printf argument>' [STATE=fixed|buggy]" >&2; exit 2; }
	@set -e; mkdir -p build; dir=$$($(WORKTREE) wrap_unknown_sequence --state $(SCREENS_STATE)); \
	$(MAKE) --no-print-directory MOSH=$$dir build/screens >build/build-screens.log 2>&1 || \
		{ echo "build failed (hunts/terminals/build/build-screens.log)" >&2; exit 1; }; \
	. pins/wrap_unknown_sequence.conf; \
	size='$(SIZE)'; \
	SCREENS_BY="make screens STATE=$(SCREENS_STATE) in hunts/terminals" \
	SCREENS_MOSH="mosh $$(sed -n 's/^AC_INIT(\[mosh\], *\[\([^]]*\)\].*/\1/p' $$dir/configure.ac) ($$(printf %.8s $$PIN_BUGGY_REF))$(if $(filter fixed,$(SCREENS_STATE)), with pins/$$PIN_FIX_PATCH)" \
	SCREENS_XTERM="$$($(HEGEL_XTERM) -version 2>/dev/null | sed -n '1s/^XTerm(\([^)]*\)).*/xterm \1/p')" \
	SCREENS_TMUX="$$($(HEGEL_TMUX) -V 2>/dev/null | head -1)" \
	SCREENS_VTERM="libvterm $$(sed -n 's/^Version: *//p' $(DEB_PFX)/lib/x86_64-linux-gnu/pkgconfig/vterm.pc 2>/dev/null)" \
	SCREENS_ALACRITTY="alacritty_terminal $$(sed -n '/^name = "alacritty_terminal"$$/{n;s/^version = "\(.*\)"$$/\1/p;}' ref_alacritty/Cargo.lock)" \
	SCREENS_GHOSTTY="libghostty-vt $$(sed -n 's/^Version: *//p' $(GHOSTTY_PFX)/lib/pkgconfig/libghostty-vt.pc 2>/dev/null)" \
	build/screens "$${size%x*}" "$${size#*x}" '$(BYTES)'

# Overnight: the pinned tests on their fixed state, where a failure is news.
test-loop:
	@mkdir -p build; n=0; while for p in $(PINS); do \
		$(MAKE) --no-print-directory test-pin PIN=$$p STATE=fixed || exit 1; done >build/loop.log 2>&1; do \
		n=$$((n + 1)); echo "loop $$n passed ($$(date +%H:%M:%S))"; \
	done; echo "loop failed — see hunts/terminals/build/loop.log"; tail -40 build/loop.log; exit 1

check-license:
	@missing=0; \
	for f in *.c *.cc *.h *.sh mosh-config/*.h Makefile project.conf pins/*.conf \
	         ref_alacritty/Cargo.toml ref_alacritty/src/*.rs; do \
		[ -f "$$f" ] || continue; \
		if ! head -3 "$$f" | grep -q "SPDX-License-Identifier[:] MIT"; then \
			echo "  MISSING: $$f"; \
			missing=$$((missing + 1)); \
		fi; \
	done; \
	if [ $$missing -ne 0 ]; then \
		echo "$$missing file(s) missing SPDX header"; \
		exit 1; \
	fi; \
	echo "All files have SPDX headers."

# build/alacritty (cargo's target directory, a minute to rebuild) stays.
clean:
	rm -f $(TESTS) build/*.o build/*.log build/tmux_feed build/xterm_feed build/screens build/mosh/*.o build/mosh/.from
