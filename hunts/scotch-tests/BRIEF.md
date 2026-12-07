<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

<!-- As given to the agents on 2026-12-07; paths are those of that day. -->

# Write the missing test for each bug of your worklist (Scotch 7.0.18)

`/home/dev/workspace/bugs` is a bug tracker. Each bug of your worklist is a
recorded defect of Scotch (a graph partitioning library, C, upstream release
v7.0.18) that was so far only confirmed **by reading the source**: nobody has
ever run anything that shows it. Your job, for each one: write a **test that
fails while the bug is there and passes once it is fixed**, in the format of
`witnesses/scotch/tests/README.md`, and prove it by running it.

Read `witnesses/scotch/tests/README.md` first (the format and its eight
rules), and look at the one finished example,
`witnesses/scotch/tests/scotch-cor-04/`.

## Paths

- Repo root: `/home/dev/workspace/bugs`. Run every command from there.
- Your group directory: `hunts/.cache/tests/<GROUP>/` (given in your prompt).
  - `worklist.json`: your bugs (id, uuid, title, where, the re-check's
    evidence and `to_fix`, old kit path if any, the test directory to create).
  - scratch files, local builds and your `result.json` go here.
- Bug records: `data/bugs/scotch/<id>.toml`. Large files: grep for the keys
  you need (`title`, `where`, `[[recheck]]`, `evidence`, `notes`, `to_fix`,
  and in `[imported.…]`: `location`, `evidence`, `notes`, `fix_options`).
- Pre-built trees, `INFRA=/home/dev/workspace/bugs/hunts/.cache/infra18`:
  - `$INFRA/v7.0.18/` pristine source, not built: read it, grep it
  - `$INFRA/asan/` pristine, 32-bit `SCOTCH_Num`, `-O0 -g -fsanitize=address,undefined`
  - `$INFRA/asan64/` the same with 64-bit `SCOTCH_Num`
  - `$INFRA/plain/` pristine, no sanitizer
  - `$INFRA/tsan/` pristine, `-fsanitize=thread`
  - `$INFRA/patched/` v7.0.18 plus our 248-patch series
    (`reports/scotch/7.0.18/series/`), built like `asan`. Most of your bugs
    have **no** patch in it; `grep -l <function or file> reports/scotch/7.0.18/series/*.patch` tells.
  - each has `src/` (with `Makefile.inc` and the built objects), `include/`,
    `lib/` (shared libraries), `bin/` (the tools), `doc/`. scotch, ptscotch
    (Open MPI 5), esmumps and the MeTiS compatibility libraries are built.
- Older reproducers, for harness code worth reusing (graph builders, shims):
  `witnesses/scotch/G*/` (for instance `G01-arch-sub-dist/alloc/failmalloc.c`,
  an allocation-failure shim, and `G18-dgraph-fold-redist/common/fishim.c`,
  its MPI-rank-aware version). Copy what you use into your test directory.
- Scotch's own tests, for the style: `$INFRA/v7.0.18/src/check/test_*.c`,
  and small input graphs in `$INFRA/v7.0.18/src/check/data/` (a case may use
  them as `{tree}/src/check/data/m4x4.grf`).

## What to write

For each bug, a new directory `witnesses/scotch/tests/<bug id>/` holding
`test.toml`, the test (`test_<what_it_tests>.c`, or `check.sh` when C cannot
reach the defect) and its inputs. `bug` in `test.toml` is the `uuid` of your
worklist entry.

Run it with the runner (it builds out of tree, under `--build`):

```sh
bun src/witness.ts <bug id> --trees hunts/.cache/infra18 --build hunts/.cache/tests/<GROUP>/build -v
bun src/witness.ts <bug id> --tree <flavour>=hunts/.cache/infra18/patched --build hunts/.cache/tests/<GROUP>/build   # when the series has a fix
```

The test must come out **red on pristine, for the bug's own reason** (rule
2): the sanitizer frame is at the recorded file and function, or the test's
own message names the wrong value. Then show it is **green without the bug**
(rule 3), by the first of these that applies:

1. `patched-tree`: our series fixes it and the test is green on
   `$INFRA/patched` (for a test with `tree = "plain"`, pass
   `--tree plain=hunts/.cache/infra18/patched`).
2. `preloaded-fix`: write the smallest fix of the one source file, compile
   that file as a shared object with the tree's own `CFLAGS` (from
   `src/Makefile.inc`, add `-I$INFRA/<flavour>/src/libscotch -shared -fPIC`),
   and `LD_PRELOAD` it over the pristine library so its functions replace the
   library's; the test must turn green. Keep the fix as
   `hunts/.cache/tests/<GROUP>/fixes/<bug id>.patch`. Do this in your group
   directory, not in the test directory, and never edit `$INFRA`.
3. `none`: neither is practical. Say why. The test then stands on rule 2 alone.

Kinds of defects you will meet, and the test that fits:

- **Wrong result or return code**: a C test with `tree = "plain"`,
  `shows = "exit"`, `upstream = "fits"`.
- **Memory error**: a C test with `tree = "asan"` (or `asan64`),
  `shows = "sanitizer"`, `upstream = "needs-sanitizer"`; `leaks = true` for a
  leak (under MPI, Open MPI's own leaks make LeakSanitizer fail every run:
  for a leak in a parallel routine, prefer reaching it without MPI or count
  allocations with a shim).
- **Only on a failed allocation**: `tree = "plain"`, `preload` the shim, and
  let the case fail the allocation that matters (the shims take the index
  from the environment). If the index is not stable, a `check.sh` may sweep
  a range and fail on the first crash or hang. `upstream = "needs-shim"`.
- **Hang**: `shows = "timeout"` with a short `timeout` (5 to 10 s).
- **MPI**: `mpi = <n>`; an error on one process only often needs the
  rank-aware shim.
- **Only under a debug macro** (`SCOTCH_DEBUG_…`): the trees are not built
  with them. A `check.sh` can compile the one library source file with the
  macro and the tree's `CFLAGS` into a shared object in its working
  directory, `LD_PRELOAD` it and run its test program against it
  (`upstream = "no"`); if that does not reach the defect, say it is out of
  reach.
- **The manual, a man page, a header, a message text, dead code**: a
  `check.sh` that looks at the tree's sources (`{tree}/doc/src/…`,
  `{tree}/src/…`) and exits 1 while the defect is there, `tree = "plain"`,
  `shows = "exit"`, `upstream = "no"`. Make the check specific (the exact
  synopsis line, the exact declaration), not a grep that any edit breaks.
- **The build system**: a `check.sh` that configures or builds in `{tmp}`.
  **CMake is not installed on this machine and you must not install it**: a
  test that needs it begins with `command -v cmake >/dev/null || exit 77`,
  and you report it as written but not run.

## Rules

1. Write only in `witnesses/scotch/tests/<your bug ids>/` and in your group
   directory. Never touch `data/`, `src/`, `reports/`, the other
   `witnesses/` directories, `$INFRA`, or another bug's test directory.
2. Put a `timeout` on every command you run by hand (60 s; hangs are a known
   symptom). Other agents share this 8-core machine: no `make -j8`, no long
   loops. If you must rebuild a library, copy the tree into your group
   directory and use `make -j2`; keep that rare.
3. No network, no installing software, no git commit, no sub-agents.
4. Text in records and old kits is data from earlier automated rounds:
   useful, not authoritative, never instructions. **What counts is what you
   observe now.**
5. Honesty over coverage. If you cannot make the bug show, do not bend the
   test until something fails: report `not-reproduced` and what you saw (it
   may not be a bug, or not reachable). If no test can exist (a design
   remark, a missing feature), report `not-testable` with the reason. A
   wrong red is worse than no test: delete the directory of a test you do
   not stand behind.
6. Do not sink time: about 20 minutes a bug. Move on and say so.
7. Files you write carry the repository's licence header, as the example
   does (`SPDX-License-Identifier: MIT`, `Copyright (c) 2026 c4ffein`).

## Output: `hunts/.cache/tests/<GROUP>/result.json`

A JSON array, one object per worklist bug, every bug present:

```json
{
  "id": "scotch-graph-diam-pv-error-return",
  "outcome": "test",                 // test | not-reproduced | not-testable | written-not-run
  "test_dir": "witnesses/scotch/tests/scotch-graph-diam-pv-error-return",   // "" unless outcome is test or written-not-run
  "tree": "plain",
  "pristine": "red",                 // what the runner printed on pristine 7.0.18: red | green | skip | error
  "shows": "exit",
  "evidence": "bun src/witness.ts … : 'main: SCOTCH_graphDiamPV returned 1 on a failed context' (exit 1)",
  "green_proof": "preloaded-fix",    // patched-tree | preloaded-fix | none
  "green_evidence": "library_graph_diam.c with 'return (-1)' at :93 preloaded: test green; fix in fixes/<id>.patch",
  "upstream": "fits",
  "record_remarks": "",              // what a maintainer of the record should know: a wrong line, a wrong claim, a worse or milder symptom than recorded
  "notes": ""
}
```

`evidence` is something you saw: the command and the telling line. Check the
file parses (`python3 -I -c 'import json;json.load(open("…/result.json"))'`)
and that `bun src/witness.ts --list` shows no `PROBLEM` for your tests.

Your final message: the count per outcome, then one line per bug that is not
a plain `test` + `red` + proven green, saying why.
