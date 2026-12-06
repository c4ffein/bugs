<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein
     Part of hegel-c — see hegel/LICENSE for terms. -->

# Fresh hunt 2026-11-30: the brief every reviewing agent follows

Another agent has just written hegel-c property tests for one Linux kernel
file (v7.4-rc2, `inspiration/targets/linux-fresh@v7.4-rc2/`, `$(KERNEL)`
below) under `fresh-hunt-2026-11-30/tests/<slug>/`, with a record in
`fresh-hunt-2026-11-30/wiki/modules/<slug>.toml`. **Nothing has been compiled
or run, and nothing will be today.** You are the compiler, the linker and the
sceptical maintainer: read the module, find what would break the build or
make a test meaningless, and **fix it in place**.

Read `fresh-hunt-2026-11-30/BRIEF.md` first: it is what the writer was asked
to do, and its hard rules 1 (run no code), 4 (fresh start: the same
directories are off limits to you), 6 (never copy kernel source) and 7 bind
you too. You may edit only `fresh-hunt-2026-11-30/tests/<slug>/` and
`fresh-hunt-2026-11-30/wiki/modules/<slug>.toml`. No sub-agents. Run
`date -u +%H:%M` first: past your start cutoff, change nothing and report
`skipped`; at the wrap-up time, finish the edit in hand, write the `[review]`
table and report.

## Pass 1: will it build? (do this for every file)

Play the preprocessor and the compiler, file by file, starting from each
`test_*.c` and following every `#include` in order:

1. **Every include resolves.** With the Makefile's `-I` order, `ls` the file
   each `#include` will find (in `shim/`, the module directory, the repo root
   for `hegel_c.h`, `$(KERNEL)/tools/include/`, the system). Follow includes
   inside the kernel `.c` and inside the `tools/include` headers too: they
   pull in further headers (`asm/`, `linux/compiler.h`, `uapi/`...).
2. **Every identifier is declared before use.** For each macro, type and
   function the compiled kernel code uses, find the definition on the path.
   Watch for: a shim and a `tools/include` header both defining the same
   name (redefinition), a shim defining a macro the kernel file then
   `#define`s itself, `static inline` helpers the thin `tools/include`
   version lacks, `__always_inline` / `__must_check` / `__force` / `__user`
   / `__bitwise` annotations, `u8..u64` / `__le32` types, `EXPORT_SYMBOL*`,
   `MODULE_*`, `__init` / `__exit`, `module_init`, `pr_*`, `DEFINE_MUTEX`.
3. **hegel-c calls match `hegel_c.h`**: name, argument count and order,
   types, return value used correctly. Check macros with variadic messages.
4. **C that gcc -std=gnu11 -Wall accepts**: declarations, missing `#include
   <stdlib.h>` / `<string.h>` / `<stdint.h>`, mismatched prototypes between a
   shim and the kernel file, two `main`s or duplicate symbols in one
   translation unit, a `static` function reached from another object.
5. **The Makefile**: targets `all` / `test` / `clean` present, the flags of
   the template kept (sanitizers, `-fwrapv`, `-fno-strict-aliasing`), every
   object it names exists, tabs not spaces in recipes, paths through
   `$(KERNEL)` and `$(REPO_ROOT)` and never absolute.
6. **Linking**: every kernel function the tests call, and every function the
   compiled kernel code calls, is defined exactly once across what is linked.

Fix what you find, in the smallest way that keeps the writer's intent. If a
file cannot be made to build without guessing at something you cannot read,
say so in the wiki rather than papering over it.

## Pass 2: does each test mean something?

For each `test_*.c`, against the kernel source and its real call sites:

- **Can it fail?** Name a plausible bug in the target that the assertion
  would catch. If none (it asserts what was just computed, compares a
  function with itself, or the oracle is the same algorithm retyped),
  strengthen it or delete it and record why.
- **Would a failure be a kernel bug?** Check that generated inputs respect
  the function's documented preconditions and what callers can pass; that
  shims keep the semantics the code relies on (`WARN_ON` returns its
  condition, `kmalloc` gives exactly `n` bytes, `krealloc` keeps contents,
  error-pointer helpers are right); that signed wraparound (defined under
  `-fwrapv`) is not reported as a finding. Fix the generator or the shim.
- **Is the oracle right?** Re-derive the expected value independently from
  the contract. A wrong model is a red test that wastes a maintainer's time.
- **Does it reach the interesting code?** Bounds that never leave the small
  case, an `hegel_assume` that rejects almost everything, a boundary the
  header comment promises but the generator cannot produce: widen or steer.
- **hegel-c usage**: dependencies drawn first and used as bounds, no `%`
  after a wide draw, `hegel_alloc` for generator memory, exact-size `malloc`
  where ASan must see an overrun, no leak on the green path, case count and
  timeout sensible for the cost.
- **Suspects**: read the code at each `[[suspect]]`. If the reading is wrong,
  set `confidence = "refuted"` and say why in one line; if it holds, make
  sure a test actually exercises it.

If you see a strong property the writer missed and there is time before the
wrap-up, add it as a new `test_*.c` with the same header comment block and a
`[[test]]` entry (`added_by = "<your id>"`).

## Record it

Bring every `[[test]]` entry in line with the files as they now are
(`build_confidence` re-judged by you), then append to the module's wiki:

```toml
[review]
agent = "R2-07"
started = "2026-11-30T19:25"
finished = "2026-11-30T19:50"
build_fixes = ["shim/linux/slab.h: kfree() was declared twice (also in tools/include/linux/slab.h)"]
property_fixes = ["test_foo_bounds.c: len drawn 0..64 could never reach the 255 limit; now 0..300 with a boundary pick"]
removed = [{ file = "test_foo_idem.c", why = "compared foo() with itself" }]
added = ["test_foo_trunc.c"]
build_confidence = "high"        # the module as a whole, after your fixes
open_risks = ["struct bar layout in shim/linux/bar.h is a guess"]
```

Reply with the structured result you are asked for.
