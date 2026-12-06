<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# linux-fresh — the fresh hunts on Linux v7.4-rc2

Two nights of agents writing hegel-c property tests for kernel files they
had never seen, **with nothing compiled or run**. Moved here from hegel-c on
2026-12-06 (they were `fresh-hunt-2026-11-09/` and `fresh-hunt-2026-11-30/`
there, never committed).

| Run | Modules | Tests | Suspects | What it was |
|---|---|---|---|---|
| `2026-11-09/` | 66 (of 74 started) | 641 | 272 | targets drawn uniformly over directories; agents claimed them |
| `2026-11-30/` | 17 (of 19 started) | 163 | 46 | targets scored for userspace reach and assigned; every module reviewed by a second agent, suspects carry a `confidence` |

Counted from the wikis: a module is a `wiki/modules/<slug>.toml`, a test one
of its `[[test]]` entries. `tests/` holds a few more directories and
`test_*.c` files (673 and 174) that no wiki describes.

Each run's own `README.md` says how it was made, and its `BRIEF.md` is what
the agents were given.

## What a suspect is here

A `[[suspect]]` in `wiki/modules/<slug>.toml` is what an agent believed
after reading one kernel file: `where`, `why`, and the `test` it wrote to
show it. None was confirmed by a run when it was written. All 318 are
**leads**, and `bun run intake` lists them as pending until each is reviewed
(`../INTAKE.md`): built, run, read against the kernel, checked against
current upstream. Expect most to end dismissed (a shim, an input no caller
produces, a property the code never promised).

Their keys are `<slug>#<n>`, the n-th suspect of that module's file. Never
reorder or delete suspects in a wiki file: add `[[item]]`s to `intake.toml`
instead.

## Running them

The run directories are as their agents left them, Makefiles and headers
included: paths in the briefs and READMEs still say `fresh-hunt-<date>/` and
`inspiration/targets/`, and file headers still say "Part of hegel-c". The
wrapper `Makefile` here hands the module Makefiles the two paths they need.

```sh
cd hunts/linux-fresh
make help
make module  RUN=2026-11-30 M=lib__math__cordic T=test   # one module: build and run
make night   RUN=2026-11-30                              # every module; logs in <run>/logs/
make summary RUN=2026-11-30
```

It needs hegel-c next to this repository (`HEGEL_C=<path>` otherwise; run
`make lib libhegel` there once) and the kernel tree in
`hunts/.cache/targets/linux-fresh@v7.4-rc2` (`KERNEL=<path>` otherwise):

```sh
git clone --depth 1 --branch v7.4-rc2 https://github.com/torvalds/linux.git \
  hunts/.cache/targets/linux-fresh@v7.4-rc2
```

A night run compiles hundreds of tests with ASan and UBSan: cap it with a
timeout, and with a memory limit that is not `ulimit -v` (ASan reserves its
shadow address space and aborts under it).

## What these runs are not

Not a blind-recall measurement and not in hegel-c's run log: the agents had
no known bug to rediscover. If a suspect turns out to be a bug that upstream
has since fixed, that is a record with `state = "fixed-upstream"`, and its
fix SHA is a candidate for hegel-c's corpus.
