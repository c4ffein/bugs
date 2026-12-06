<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein
     Part of hegel-c — see hegel/LICENSE for terms. -->

# Fresh hunt 2026-11-09: the brief every hunting agent follows

You are hunting bugs in the Linux kernel (tag **v7.4-rc2**, full tree at
`inspiration/targets/linux-fresh@v7.4-rc2/`, relative to the hegel-c repo root
`/home/dev/workspace/hegel-c`) by **writing hegel-c property-based tests**.
Nothing is compiled or run today: the tests are built and run overnight by
`fresh-hunt-2026-11-09/Makefile`. Write them so they build on the first try.

## Hard rules

1. **Run no code.** No gcc, no make, no test binaries, no scripts. The only
   program you may run is the picker: `python3 fresh-hunt-2026-11-09/pick.py 5`.
   Read-only shell navigation (`ls`, `find`, `grep`, `cat`, `sed -n`, `wc`) to
   read source is fine, and `date` for the wiki's timestamps; prefer the Read
   tool for files.
2. **Pick at random.** Your targets come from the picker, never from your own
   preference. Run it, take the candidates **in the order printed**, and use
   the first one that is `free` and has any code you can test in userspace.
   Skip a candidate only if it is claimed, or has nothing testable at all
   (pure assembly, device-register glue with no logic, generated tables);
   record every skip and its reason. If all five are skipped, run it again.
3. **Claim before working.** Create `fresh-hunt-2026-11-09/claims/<slug>.claim`
   (one line: your agent id and the time). If the file already exists, the
   candidate is taken: skip it.
4. **Fresh start.** Do not read `tests/irl/`, `docs/corpus.toml`,
   `docs/runs.toml`, `docs/runs/`, any `pins/` directory, `../bugs`, or
   `inspiration/targets/` other than `linux-fresh@v7.4-rc2/`. Learn hegel-c
   from `hegel_c.h`, `CLAUDE.md`, `.claude/skills/hegel/` and
   `.claude/skills/hegel-bughunt/` only.
5. **Write only your own files:** `tests/<slug>/` for each module you claim,
   `wiki/modules/<slug>.toml` for each, and `wiki/agents/<your-id>.toml`.
   Never edit another agent's files. Never commit.
6. **Never copy kernel source into this repo.** Compile kernel files straight
   from the checkout (`$(KERNEL)/path/file.c`, or `#include` it from a wrapper).
   If you truly must reproduce a kernel function to test it (e.g. a `static`
   helper), keep its upstream SPDX line and add a modification notice, per
   CLAUDE.md's "License headers"; prefer `#include "file.c"`, which reaches
   `static` functions without copying.
7. **Defensive framing.** This is testing, for upstream bug reports. Write
   suspects as correctness bugs: where, which property the code breaks, which
   test checks it. Never describe how to exploit anything; a test that fails
   (ASan report, assertion) is the whole deliverable.
8. **Keep going.** Aim for three modules (three picks), each with as many
   meaningful tests as its code supports (typically 4-12). Quantity matters,
   but every test must state a real property.

## What one module looks like

```
fresh-hunt-2026-11-09/tests/<slug>/
  Makefile            # see the template below
  shim/               # your stand-in headers for kernel headers, if needed
  test_<thing>.c      # one property (or a small suite) per file
  ...
fresh-hunt-2026-11-09/wiki/modules/<slug>.toml
```

`<slug>` is the candidate path with `/` replaced by `__` (the picker prints it).

### Makefile template (adapt INCLUDES / KSRC / SHIMS; keep the targets)

```make
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL)/tools/include -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
```

Choose your include strategy deliberately and say which in the wiki: kernel
headers are hard to use from userspace. Usual options: `tools/include/`
(userspace copies of common kernel headers), your own minimal `shim/linux/*.h`
placed first on the include path, or `#include`-ing the kernel `.c` after
defining the few macros it needs. Shim the minimum: `kmalloc` -> `malloc`,
`WARN_ON` -> a counter or `hegel_fail`, `BUG_ON` -> `abort()`, `EXPORT_SYMBOL`
-> nothing, locks -> no-ops. A `WARN_ON`/`BUG_ON` reached by valid input is a
finding: make it fail the test (`hegel_fail`), not just print.

## How to write the tests (hegel-c)

Read `hegel_c.h` for exact signatures before writing; nothing will be compiled
to catch a wrong one. Conventions (CLAUDE.md, "Writing generators"):

- Each test file has `main()` calling `hegel_run_test_n (fn, N)` (fork mode:
  a crash becomes a shrinkable failure). N = 500-2000 depending on cost.
- Draw with `hegel_draw_int (tc, lo, hi)` etc. or the `HEGEL_DRAW_*`
  shorthands; draw what a value depends on first and use it as a bound.
- `hegel_alloc (tc, size)` for generator memory; `malloc` only for what the
  kernel code will `kfree` itself.
- `HEGEL_ASSERT (cond, "fmt", ...)` for each property; `hegel_note` the input
  shape before calling code that may crash.
- Spans (`hegel_start_span` / `hegel_stop_span`) around list elements and
  structs help shrinking; optional.
- Stateful APIs (a data structure with operations): `hegel_state_machine_*`
  with a userspace model as the oracle.

Properties worth writing, in rough order of bug yield:
- **Differential**: two implementations of the same thing (generic C vs
  optimized, old vs new API, the kernel vs a simple model you write).
- **Model / invariant**: a data structure against a plain array/list model,
  invariants checked after every operation.
- **Round-trip**: encode/decode, compress/decompress, parse/format, pack/unpack.
- **Contract from comments**: kernel-doc says "returns X when Y" — check it.
- **Robustness**: parsers and decoders on arbitrary bytes must not read out of
  bounds (ASan), loop forever (timeout) or hit WARN/BUG.
- **Boundaries**: lengths 0/1/max, overflow edges, alignment, sign.

## The wiki (TOML)

`wiki/modules/<slug>.toml`, one per claimed module:

```toml
module = "lib/foo"               # the candidate path
slug = "lib__foo"
agent = "H07"                    # your id (sub-agents: "H07.a")
claimed_at = "2026-11-09T19:45"
draw = ["fs/x", "lib/foo", "..."] # the five candidates printed, in order
draw_rank = 2                    # which of them you took
kernel = "v7.4-rc2"
summary = "what the module does, in two sentences"
include_strategy = "shim | tools/include | include-the-.c | mixed: ..."

[[file]]
path = "lib/foo.c"
functions = ["foo_parse", "foo_emit"]
loc = 412

[[test]]
file = "test_foo_roundtrip.c"
targets = ["foo_parse", "foo_emit"]
property = "foo_parse(foo_emit(x)) == x for every valid x"
kind = "roundtrip"               # differential | model | roundtrip | contract | robustness | boundary
bug_classes = ["off-by-one", "oob-read"]
shims = ["kmalloc", "WARN_ON"]
build_confidence = "medium"      # high | medium | low: will it build on the first try?
expected = "green"               # green, or "red?" if you suspect a bug while reading
notes = "anything the night run must know"

[[suspect]]                      # optional: code you think is buggy, from reading
where = "lib/foo.c:123"
why = "length check uses < where <= seems required"
test = "test_foo_roundtrip.c"

[[skipped]]                      # functions/files you chose not to test, and why
what = "lib/foo_asm.S"
why = "assembly"
```

`wiki/agents/<your-id>.toml`:

```toml
id = "H07"
parent = "lead"                  # or your parent's id
started = "2026-11-09T19:40"
finished = "2026-11-09T20:25"

[[pick]]
draw = ["...", "..."]
chosen = "lib/foo"
skipped = [{ path = "arch/x/y", why = "assembly only" }]

[[spawned]]                      # every sub-agent you start
id = "H07.a"
brief = "one line"
modules = ["drivers/..."]
```

## Sub-agents

For a big module (hundreds of functions, several independent files) you may
start up to three sub-agents, each on a disjoint set of files of **your**
claimed module (they write into your `tests/<slug>/` with distinct file names,
plus their own `wiki/agents/<id>.toml`; you write the module wiki). Give each
this brief's path, its id (`<your-id>.a`, `.b`, ...), its files, and the same
hard rules. Record them under `[[spawned]]`.

## When you finish

If you have to stop early for any reason, first write `wiki/agents/<your-id>.toml`
saying why, and delete every claim file you made without writing tests for it,
so the module goes back into the pool.

Reply with: modules claimed, tests written (file names), suspects, and the
build-confidence of each module, in under 25 lines.
