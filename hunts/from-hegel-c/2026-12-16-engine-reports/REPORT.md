<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# Engine reports hegel-c has drafted and not sent

Written 2026-12-16 in the hegel container, for intake in c4ffein/bugs.
hegel-c's `CLAUDE.md` says of these drafts that they "wait there to be sent
and to get their entries in c4ffein/bugs, where engine bugs are tracked".
This is the second half. Nothing here was posted upstream.

## Where everything is

Nothing is copied into this directory. Each finding names files of
c4ffein/hegel-c at `8a6455c`, under `docs/upstream/`:

| Finding | Folder | Issue text | Reproducer | Fix |
|---|---|---|---|---|
| 1 `libhegel-clone-draw-order` | `clone-draw-order/` | `issue.md` | `repro.c` | none |
| 2 `libhegel-grammar-shrink-cap` | `grammar-shrink-cap/` | `issue.md` | `repro.c` | `fix.patch`, `pr.md` |
| 3 `libhegel-shrink-budget-not-reported` | `grammar-shrink-cap/` | `signal-issue.md` | `repro.c` | none (a feature request) |
| 4 `libhegel-format-nanosecond` | `format-nanosecond/` | `issue.md` | `repro.c` | `fix.patch`, `pr.md` |
| 5 `libhegel-float-exclusive-infinity` | `float-exclusive-infinity/` | `issue.md` | `repro.c` | `fix.patch`, `pr.md` |
| 6 `libhegel-datetime-shrinks-to-next-midnight` | `temporal-shrink/` | `issue-datetime-pair.md` | `temporal_shrink.c pair` | `fix-datetime-pair.patch`, `pr-datetime-pair.md` |
| 7 `libhegel-zoned-gap-shrinks-to-gap-end` | `temporal-shrink/` | `issue-gap-time.md` | `temporal_shrink.c gap` | `fix-gap-time.patch`, `pr-gap-time.md` |
| 8 `libhegel-leap-day-not-nearest` | `temporal-shrink/` | `issue-leap-day.md` | `temporal_shrink.c leap` | none |

Each issue text states the version, the cause with file and line, and the
expected behaviour. Reports 2 to 8 were written 2026-12-10 against libhegel
0.53.5 (`main` at `fad16118d`), report 1 on 2026-12-14 against tag
`libhegel/0.53.5` (`68729ba2a`).

Not handed over: `docs/upstream/collection-average-size.md`, a feature
request for the collection protocol with no defect behind it.

## Re-run on 2026-12-16

Each reproducer was built against the engine hegel-c pins (libhegel 0.53.5,
built from the `deps/hegel` submodule) and run once more:

```sh
cd <hegel-c>      # after `make libhegel`
gcc -O1 -o /tmp/r docs/upstream/<folder>/<file>.c -Ideps/hegel/libhegel/include \
    $PWD/build/libhegel.so -Wl,-rpath,$PWD/build -lm
```

| Finding | Command | Result |
|---|---|---|
| 1 | `repro` (seed 4242) | exit 1: `int` the same in every order; `date`, `time`, `offset` differ between `AAABBB` and `BBBAAA` |
| 2, 3 | `repro 31` | `first failing string 3080 chars, reported 1286 chars (the minimum is 6)`; the engine's debug line `492949 calls of which 500 shrank` |
| 4 | `repro` | exit 1: `5 out-of-range nanosecond value(s) printed as a valid one` |
| 5 | `repro` | exit 1: 2000 of 2000 draws return the excluded infinity, widths 32 and 64, both signs |
| 6 | `temporal_shrink pair 20` | `0 of 20 failing seeds end on 2038-01-19T03:14:08` (all on `2038-01-20T00:00:00`) |
| 7 | `temporal_shrink gap 20` | `0 of 20 failing seeds end on 2000-04-02T02:00:00` (all on `02:59:58.999999999`) |
| 8 | `temporal_shrink leap 20` | `7 of 20 failing seeds end on 2000-02-29` |

## Not checked

- **Current upstream.** Nothing newer than 0.53.5 was built, and
  hegeldev/hegel's issues and pull requests were not searched for any of the
  eight. `hunts/INTAKE.md` step 2 is all still to do.
- **The fix patches** were not re-applied or re-tested on 2026-12-16; what
  each was tested with is in its `pr*.md`.
- Finding 3 quotes an upstream draft pull request (#130) from the draft of
  2026-12-10; its state today is unknown.
- One more lead, **not** a finding here because it is not reduced to raw
  libhegel: with an unmerged hegel-c feature (workers drawing from clones of
  one test case), pools created by two workers gave failures carrying the
  engine's nondeterminism caveat (5 of 10 runs in one mode, 10 of 10 in the
  other). hegel-c `TODO.md`, the multi-threaded entry, has it; a subagent
  traced it to a shared id counter in `core/state.rs`, which nobody
  re-verified.

## For the records

- Two libhegel records exist already (`libhegel-float-simplest-nonzero`,
  `libhegel-span-mutation-label-order`); neither is one of these eight.
- 6 and 7 share a symptom family (temporal shrink quality) but have
  different causes and separate fixes; 2 and 3 share a reproducer.
- A human decides what goes upstream; the texts to post are the issue files.
