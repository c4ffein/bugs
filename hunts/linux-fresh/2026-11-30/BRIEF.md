<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein
     Part of hegel-c — see hegel/LICENSE for terms. -->

# Fresh hunt 2026-11-30: the brief every writing agent follows

You are hunting bugs in the Linux kernel (tag **v7.4-rc2**, full tree at
`inspiration/targets/linux-fresh@v7.4-rc2/`, relative to the hegel-c repo root
`/home/dev/workspace/hegel-c`; called `$(KERNEL)` below) by **writing hegel-c
property-based tests** for ONE kernel source file you were assigned. Nothing
is compiled or run today: the tests are built and run later by
`fresh-hunt-2026-11-30/Makefile`. A second agent reviews your module after
you. What counts is **well thought-out code**: a test that builds on the first
try and states a property the kernel is actually bound to. Ten shallow tests
are worth less than four that a maintainer would accept as a bug report.

Your prompt gives you: your agent id, your target (a kernel `.c` path), its
slug, and two UTC times (start cutoff, wrap-up).

## Hard rules

1. **Run no code.** No gcc, no make, no test binaries, no scripts, no python.
   Read-only shell (`ls`, `find`, `grep`, `cat`, `sed -n`, `wc`) to read
   source is fine, and `date -u` for the clock; prefer the Read tool.
2. **The clock.** Run `date -u +%H:%M` first. If it is past your start cutoff,
   write nothing and report `skipped` with reason `deadline`. Check the clock
   again before each new test file; at the wrap-up time stop adding tests,
   bring the Makefile and the wiki in line with what exists, and report. Never
   leave a half-written file: finish it or delete it.
3. **Your target is assigned, not chosen.** Test the assigned file. You may
   pull in the files it cannot be separated from (its header, a sibling it
   calls). If, after reading it, nothing in it can be tested in userspace
   (it only drives hardware, or every function needs a live kernel object you
   cannot stand in for), write only `wiki/modules/<slug>.toml` with
   `status = "skipped"` and the reason, and report `skipped`. Do not pick a
   replacement.
4. **Fresh start.** Do not read `tests/irl/`, `docs/corpus.toml`,
   `docs/runs.toml`, `docs/runs/`, any `pins/` directory, `../bugs`,
   `fresh-hunt-2026-11-09/`, other agents' directories under
   `fresh-hunt-2026-11-30/tests/`, or `inspiration/targets/` other than
   `linux-fresh@v7.4-rc2/`. Do not read the kernel's git history (there is
   none in the checkout). Learn hegel-c from `hegel_c.h`,
   `.claude/skills/hegel/` (SKILL.md, `references/c/reference.md`) and
   `.claude/skills/hegel-bughunt/` (SKILL.md, `references/c/reference.md`),
   and from `tests/selftest/*.c` for worked examples of the API.
5. **Write only your own files:** `fresh-hunt-2026-11-30/tests/<slug>/` and
   `fresh-hunt-2026-11-30/wiki/modules/<slug>.toml`. Never commit. Do not
   start sub-agents.
6. **Never copy kernel source into this repo.** Compile kernel files straight
   from the checkout (`$(KERNEL)/path/file.c` in the Makefile, or `#include`
   it from a wrapper: that reaches `static` functions without copying). If
   you must reproduce a kernel declaration in a shim (a struct layout, a
   macro), keep it minimal; a shim header that reproduces kernel text keeps
   the upstream SPDX line of the file it comes from plus a modification
   notice, per CLAUDE.md's "License headers". Everything you author yourself
   starts with the MIT SPDX header.
7. **Defensive framing.** This is testing, for upstream bug reports. Write
   suspects as correctness bugs: where, which property the code breaks, which
   test checks it. Never describe how to exploit anything.

## Method: in this order

**1. Read before you write.** Read the whole target file and its header.
Then find its contract from outside: kernel-doc comments, `Documentation/`,
and **two or three real call sites** (`grep -rn 'func_name(' $(KERNEL)
--include=*.c | head`). The callers tell you which inputs the kernel can
actually produce and what they rely on afterwards. Write nothing until you
can state, for each function you will test, its preconditions and what it
promises.

**2. Choose properties a maintainer would sign.** For every test, be able to
answer: *if this fails, which sentence of the contract was broken?* Kinds, in
rough order of bug yield:

- **Differential**: two implementations of the same thing: generic C against
  an optimized path, old API against new, the kernel against a model you
  write. The model must be *independently simple* (a naive O(n²) loop, a plain
  array, wide arithmetic in `__int128`, bit-at-a-time) — never the same
  algorithm retyped, which only tests your typing.
- **Model / invariant**: a data structure against a plain array or list, with
  the structure's own invariants checked after every operation
  (`hegel_state_machine_*`, see `tests/selftest/` for the pattern).
- **Round-trip**: encode/decode, compress/decompress, parse/format,
  pack/unpack, in whichever direction the contract promises.
- **Contract from comments and callers**: "returns the number of bytes
  written, never more than size", "the result is NUL-terminated", "idempotent".
- **Robustness**: a parser or decoder fed arbitrary bytes must not read or
  write out of bounds (ASan), must terminate (the per-case timeout), must not
  reach `WARN`/`BUG`. Only for code whose input is genuinely untrusted
  (on-disk, on-wire, from userspace); say in the test why it is.
- **Boundaries**: lengths 0 / 1 / max, the last valid index, values around
  2^31 / 2^32 / 2^63, sign, alignment, empty and full containers. Draw these
  on purpose (a bool that picks "boundary" over "anywhere"), don't hope the
  engine lands on them.
- **Error paths**: an allocation that fails must leave no leak and no
  half-built state. Draw `fail_at` (which allocation fails, or none) *before*
  calling the code; the shim's allocator counts and returns NULL on that one;
  assert that live allocations are back to the starting count after the
  failed call (and after the matching free on success).

**3. Guard against artifacts.** A red test that is not a kernel bug costs
more than a missing test. Before writing each property, rule out:

- *Inputs the kernel cannot produce.* Respect documented preconditions; build
  them into the generator (draw the dependency first, use it as a bound),
  don't filter with `hegel_assume` unless rejection is rare.
- *Shims that change behaviour.* `kmalloc(n)` -> `malloc(n)` of exactly `n`
  (so ASan sees a one-byte overflow; `kzalloc` -> `calloc`); `krealloc`
  keeps contents; `GFP` flags ignored; locks -> no-ops; `likely`/`unlikely`
  -> identity. `WARN_ON(x)` must still evaluate and return `x`, and call
  `hegel_fail` when it fires on valid input; `BUG_ON` -> `hegel_fail`.
  `EXPORT_SYMBOL`, `MODULE_*`, `__init` -> nothing. Never shim away a check
  the code relies on.
- *The wrong configuration.* The kernel is `-std=gnu11 -fno-strict-aliasing
  -fwrapv`, 64-bit little-endian here: signed overflow wraps by definition
  (not a finding); a shift by >= width or an out-of-bounds index is one. If
  the code has `CONFIG_*` variants, say which you compile and why.
- *Tests that cannot fail.* Asserting what the code just computed, comparing a
  function with itself, or a property so weak every implementation passes.
  For each test, name one plausible bug it would catch.

**4. Write for a build nobody will check today.** Nothing compiles your code
before the night run, so do the compiler's job by reading:

- For every `#include` in every file you compile (yours and the kernel's),
  find the header that will satisfy it: `ls` it in `shim/` or in
  `$(KERNEL)/tools/include/`. `tools/include/` holds userspace versions of
  many kernel headers (`linux/types.h`, `linux/kernel.h`, `linux/list.h`,
  `linux/bitops.h`, `linux/bitmap.h`, `linux/overflow.h`, `linux/err.h`,
  `linux/string.h`, `linux/slab.h`...): the kernel's own userspace tools
  build with them, so prefer them to hand-written shims, and put `shim/`
  first on the path for what they lack. Read the `tools/include` header
  before relying on it: some are thinner than the real one.
- For every macro, type and function the kernel file uses that is not defined
  in it, find its definition on your include path. One missing symbol loses
  the whole module.
- Check every hegel-c call against `hegel_c.h` (exact name, argument order,
  types). `hegel_draw_bytes` and `hegel_draw_text` have a buffer contract:
  read it.
- Do not put the real `$(KERNEL)/include` on the include path: it drags in
  `asm/` and generated headers that do not exist in userspace. Forward
  single headers from a shim when they are self-contained.
- Keep each test file independent: one `main()`, one property (or a small
  suite via `hegel_suite_*`), no dependence on another test's objects beyond
  the shared `shim/` and a shared `common.h` if you want one.

## What one module looks like

```
fresh-hunt-2026-11-30/tests/<slug>/
  Makefile            # the template below, adapted
  shim/               # stand-in headers, only what tools/include lacks
  common.h            # optional: the include of the kernel .c, shared generators
  test_<thing>.c      # one property per file
fresh-hunt-2026-11-30/wiki/modules/<slug>.toml
```

### Makefile template (adapt CPPFLAGS / objects; keep targets and flags)

```make
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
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

all: $(TESTS)
%: %.c $(wildcard shim/*.h shim/*/*.h *.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
```

With this template a test reaches the kernel code by `#include`-ing the
kernel `.c` (through `common.h`, after the macros it needs), passing
`-DKERNEL_FILE_...` or `-I$(KERNEL)/<dir>` as needed; the kernel code is then
built with the sanitizers, which is the point. If you compile kernel files as
separate objects instead, give them the same `CFLAGS`.

## How to write the tests (hegel-c)

- `main()` calls `hegel_run_test_n (fn, N)` (fork mode: a crash or a timeout
  becomes a shrinkable failure). N = 500-3000 depending on cost per case.
- Draw with `hegel_draw_int (tc, lo, hi)`, `hegel_draw_u64`, `hegel_draw_usize`,
  `hegel_draw_bytes`, ... or the `HEGEL_DRAW_*` shorthands. Draw what a value
  depends on first and use it as a bound; never draw wide and reduce with `%`.
- `hegel_alloc (tc, size)` for generator memory (zeroed, freed for you).
  When the code under test must see an exact-size heap buffer so ASan catches
  an overrun, use `malloc (n)` of exactly `n` and `free` it on the green path.
- `HEGEL_ASSERT (cond, "fmt", ...)` and the comparison asserts
  (`HEGEL_ASSERT_EQ (a, b, "fmt", ...)`, `_LE`, `_BYTES_EQ`, ...) for each
  property; `hegel_note` the input's shape before calling code that may crash.
- Spans around list elements and structs help shrinking; optional.
- A hunt for hangs sets a short timeout (`hegel_run_options.timeout_ms`, a few
  hundred ms) through `hegel_run_test_with`.

Every test file opens, after the SPDX header, with a comment block:

```c
/* Target:    lib/foo.c  foo_parse(), foo_emit()
** Property:  foo_parse (foo_emit (x)) == x for every x foo_emit accepts
** Contract:  lib/foo.c:88 kernel-doc ("the inverse of foo_emit"); caller
**            drivers/x/y.c:412 feeds foo_emit output back to foo_parse
** Inputs:    x: len 0..4096 (callers cap at PAGE_SIZE), any bytes
** Would catch: an off-by-one in the length prefix; a dropped trailing byte
** Artifact risk: none known | "shim/linux/bar.h stands in for ..., so ..." */
```

## The wiki (TOML): `wiki/modules/<slug>.toml`

```toml
# (MIT SPDX header, as comments)
module = "lib/foo.c"             # your assigned target
slug = "lib__foo"
agent = "W2-07"                  # your id
status = "written"               # written | skipped
started = "2026-11-30T18:45"     # UTC, from date -u
finished = "2026-11-30T19:20"
kernel = "v7.4-rc2"
summary = "what the file does, in two sentences"
contract_sources = ["lib/foo.c kernel-doc", "Documentation/...", "callers: drivers/x/y.c:412, fs/z.c:90"]
include_strategy = "tools/include + shim/linux/{a,b}.h; the test includes the kernel .c via common.h"
config = "CONFIG_FOO_BAR off (default); 64-bit little-endian"
build_risks = ["shim/linux/bar.h: guessed struct bar layout from include/linux/bar.h:40"]

[[file]]
path = "lib/foo.c"
functions = ["foo_parse", "foo_emit"]
loc = 412

[[test]]
file = "test_foo_roundtrip.c"
targets = ["foo_parse", "foo_emit"]
property = "foo_parse(foo_emit(x)) == x for every valid x"
kind = "roundtrip"               # differential | model | roundtrip | contract | robustness | boundary | error-path
contract = "lib/foo.c:88"
would_catch = "an off-by-one in the length prefix"
build_confidence = "medium"      # high | medium | low
expected = "green"               # green, or "red?" if you suspect a bug while reading
notes = ""

[[suspect]]                      # optional: code you think is wrong, from reading
where = "lib/foo.c:123"
why = "length check uses < where the caller at fs/z.c:90 needs <="
test = "test_foo_roundtrip.c"
confidence = "low"               # low | medium | high

[[skipped]]                      # functions you chose not to test, and why
what = "foo_ioctl"
why = "needs a live struct file"
```

## When you finish

Reply with the structured result you are asked for: status, slug, the test
file names, how many suspects, your overall build confidence, and a one-line
note. Keep the note factual: what the reviewer should look at first.
