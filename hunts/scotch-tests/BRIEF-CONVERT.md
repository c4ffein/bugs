<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

<!-- As given to the agents on 2026-12-07; paths are those of that day. -->

# Turn the reproducer of each bug of your worklist into a test (Scotch)

`/home/dev/workspace/bugs` is a bug tracker. Each bug of your worklist is a
recorded defect of Scotch (a graph partitioning library, C, upstream releases
v7.0.17 and v7.0.18) that **was reproduced by a run on 2026-12-06**: its
record says which command was run and what it printed. Those reproducers are
loose programs and scripts that print things for a reader to interpret. Your
job, for each bug: write a **test that fails while the bug is there and passes
once it is fixed**, in the format of `witnesses/scotch/tests/README.md`, and
prove it by running it.

Read `witnesses/scotch/tests/README.md` first (the format and its eight
rules). Finished examples to look at:

- `witnesses/scotch/tests/scotch-cor-04/` : one shared program, seven cases, three still red in 7.0.18
- `witnesses/scotch/tests/scotch-ps2-g01-arch-sub-dist-1/` : two programs (`[program]`), a wrong result
- `witnesses/scotch/tests/scotch-ps-cor-3/` : every allocation of a call made to fail in turn, leaks reported

## Paths

- Repo root: `/home/dev/workspace/bugs`. Run every command from there.
- Your group directory: `hunts/.cache/tests/<GROUP>/` (given in your prompt).
  - `worklist.json`: your bugs. For each: `id`, `uuid`, `title`, `where`,
    `presence_7017` / `presence_7018` (`present`, `partially-fixed`, `fixed`,
    or empty when the record does not say), `residue_7018` (what is left when
    partially fixed), `recheck` (the run of 2026-12-06 on pristine 7.0.18:
    `evidence` is the command and the telling line, `to_fix`, `notes`,
    `patched` says how our own patch series fared), `existing` (the
    reproducers the record names), `recheck_dir`, `patch_files` (the patches
    of our series that name this bug), `test_dir` (the directory to create).
  - scratch files, local builds and your `result.json` go here.
- Where the old reproducers are:
  - `witnesses/scotch/G…/` : committed "kits" (a `README`, `run.sh`, C drivers, inputs)
  - `witnesses/scotch/recheck-2026-12-06/<old group>/` : programs written during the re-check
  - `recheck_dir` (`hunts/.cache/recheck/<old group>/`) : the re-check's whole
    working directory, with its run outputs and sometimes local builds.
    **Read only.** In its evidence strings, `kit/` means the committed kit of
    that group and `$INFRA` the trees below.
- Bug records: `data/bugs/scotch/<id>.toml`. Large files: grep for the keys
  you need (`[[recheck]]`, and in `[imported.…]`: `location`, `evidence`,
  `notes`, `fix_options`).
- Pre-built trees of **7.0.18**, `INFRA=/home/dev/workspace/bugs/hunts/.cache/infra18`:
  - `$INFRA/v7.0.18/` pristine source, not built: read it, grep it
  - `$INFRA/asan/` pristine, 32-bit `SCOTCH_Num`, `-O0 -g -fsanitize=address,undefined`
  - `$INFRA/asan64/` the same with 64-bit `SCOTCH_Num`
  - `$INFRA/plain/` pristine, no sanitizer
  - `$INFRA/tsan/` pristine, `-fsanitize=thread`
  - `$INFRA/patched/` v7.0.18 plus our 248-patch series
    (`reports/scotch/7.0.18/series/`), built like `asan`
  - each has `src/` (with `Makefile.inc` and the built objects), `include/`,
    `lib/` (shared libraries), `bin/` (the tools), `doc/`. scotch, ptscotch
    (Open MPI 5), esmumps and the MeTiS compatibility libraries are built.
- One pre-built tree of **7.0.17**: `/home/dev/workspace/bugs/hunts/.cache/infra17/asan`
  (built like `$INFRA/asan`). It is the only 7.0.17 build: give it to the
  runner as whatever flavour your test asks for.
- Scotch's own tests, for the style: `$INFRA/v7.0.18/src/check/test_*.c`, and
  small input graphs in `$INFRA/v7.0.18/src/check/data/` (a case may use them
  as `{tree}/src/check/data/m4x4.grf`).

## What to write

For each bug, a new directory `witnesses/scotch/tests/<bug id>/` holding
`test.toml`, the test (`test_<what_it_tests>.c`, or `check.sh` when C cannot
reach the defect) and its inputs. `bug` in `test.toml` is the `uuid` of your
worklist entry.

**Do not carry the old driver over as it is.** It printed values and exited
0, or relied on someone reading a sanitizer transcript. Write the small test
upstream would want: it sets up the input, calls the routine, and checks the
right behaviour itself ("the invalid file is rejected", "both parts are
within the balance bound", "every process returns the same error"). Keep
from the old reproducer what makes the bug show: the input, the strategy
string, the process count, the allocation that fails.

Run it with the runner (it builds out of tree, under `--build`):

```sh
B=hunts/.cache/tests/<GROUP>/build
bun src/witness.ts <bug id> --trees hunts/.cache/infra18 --build $B -v                       # pristine 7.0.18
bun src/witness.ts <bug id> --tree <flavour>=hunts/.cache/infra18/patched --build $B         # our series
bun src/witness.ts <bug id> --tree <flavour>=hunts/.cache/infra17/asan --build $B            # 7.0.17
```

What the test must show depends on the record:

- **`presence_7018` = `present`**: red on pristine 7.0.18, **for the bug's
  own reason** (rule 2): the sanitizer frame is at the recorded file and
  function, or the test's own message names the wrong value.
- **`partially-fixed`**: one case per input that upstream fixed or could fix
  separately. The cases 7.0.18 fixed are green on 7.0.18 and red on the
  7.0.17 tree; the cases of `residue_7018` are red on 7.0.18. Keep both: the
  test then reads "2 of 6 cases red".
- **`fixed`** (fixed by 7.0.18): red on the 7.0.17 tree, green on pristine
  7.0.18. It is the regression test of upstream's fix.

Then show it is **green without the bug** (rule 3), by the first of these
that applies:

1. `patched-tree`: `recheck.patched` is `green` and the test is green on
   `$INFRA/patched`. Only a proof for tests with `tree = "asan"` or
   `"plain"`: that tree is a 32-bit ASan build, so a 64-bit-only or
   ThreadSanitizer-only bug is green there whatever the patch does.
2. `upstream-fix`: for a `fixed` bug and for the fixed cases of a
   `partially-fixed` one, red on 7.0.17 and green on 7.0.18 is the proof.
3. `preloaded-fix`: write the smallest fix of the one source file, compile
   that file as a shared object with the tree's own `CFLAGS` (from
   `src/Makefile.inc`, add `-I$INFRA/<flavour>/src/libscotch -shared -fPIC`),
   and `LD_PRELOAD` it over the pristine library so its functions replace the
   library's; the test must turn green. Keep the fix as
   `hunts/.cache/tests/<GROUP>/fixes/<bug id>.patch`. Do this in your group
   directory, not in the test directory, and never edit `$INFRA`.
4. `fixed-tree-copy`: for a test that reads or compiles the tree's sources
   (a `check.sh`), nothing can be preloaded: make a tree of symbolic links to
   the pristine one in your group directory, replace the one file by a
   **real** fixed copy (never write through a link: the trees are read-only,
   on purpose), and give it to the runner with `--tree`.
5. `none`: none is practical. Say why. The test then stands on rule 2 alone.

The runner loads a fix itself: `--preload <fix.so>` puts it over the tree's
libraries in every test program (and sets what ASan needs). A parallel source
file (`dgraph_*.c`, `bdgraph_*.c`…) compiles with `mpicc` and
`-DSCOTCH_PTSCOTCH`. With `-v` the runner prints the last lines of every
case, green ones too: check that a green case is green for the right reason.

When the test is green on the patched tree only because the patch of
*another* bug makes the failing path unreachable, say so in `notes`.

Kinds of defects, and the test that fits:

- **Wrong result or return code**: a C test with `tree = "plain"`,
  `shows = "exit"`, `upstream = "fits"`.
- **Memory error**: a C test with `tree = "asan"` (or `asan64` when it only
  shows with 64-bit integers), `shows = "sanitizer"`,
  `upstream = "needs-sanitizer"`; `leaks = true` for a leak (under MPI, Open
  MPI's own leaks make LeakSanitizer fail every run: for a leak in a
  parallel routine, reach it without MPI if you can).
- **Only on a failed allocation**: `preload = ["../_common/fishim.c"]` and
  `#include "../_common/fishim.h"` (read both, and the README's paragraph).
  Prefer the loop that makes every allocation of the call fail in turn, as
  `scotch-ps-cor-3` does: allocation indices move between versions and, with
  threads, between runs. Under MPI, when one process must fail alone, use
  `env = { FI_RANK = "1", FI_NTH = "3" }` in the case, or arm the shim in the
  program on the one rank. To fail the allocation of one routine without
  meeting the unchecked allocations of others on the way (one bug per test),
  add `FI_FROM = "<routine name>"` (its own `malloc ()` calls) or
  `FI_FOR = "<routine name>"` (those and its `memAllocGroup ()` calls). The shim works on `asan` and `plain` trees.
  `upstream = "needs-shim"`. Do not write another shim.
- **Hang**: `shows = "timeout"` with a short `timeout` (5 to 10 s), and a
  green path that ends well within it even on a busy machine.
- **MPI**: `mpi = <n>`.
- **Data race**: `tree = "tsan"`, `shows = "sanitizer"`.
- **Only under a debug macro** (`SCOTCH_DEBUG_…`): the trees are not built
  with them. A `check.sh` can compile the one library source file with the
  macro and the tree's `CFLAGS` into a shared object in its working
  directory, `LD_PRELOAD` it and run its test program against it
  (`upstream = "no"`).
- **A command-line tool** (`gmap`, `gord`, `gtst`, `dgpart`…): cases may run
  `{tree}/bin/<tool>` directly when its exit status or a sanitizer report is
  the whole check; a `check.sh` when the output must be looked at.
- **The manual, a man page, a header, a message text, dead code, a
  Makefile**: a `check.sh` that looks at the tree (`{tree}/doc/src/…`,
  `{tree}/src/…`) or builds in `{tmp}`, and exits 1 while the defect is
  there; `tree = "plain"`, `shows = "exit"`, `upstream = "no"`. Make the
  check specific (the exact synopsis line, the exact rule), not a grep that
  any edit breaks, and strip comments before looking for a caller of a
  routine. `{tree}` is read-only: copy what you build, and `chmod -R u+w`
  the copy. When a case cannot decide (a prerequisite fails for another
  reason), exit 77 with a message, not 1.
- **CMake is not installed on this machine and you must not install it**: a
  test that needs it begins with `command -v cmake >/dev/null || exit 77`,
  and you report it as `written-not-run`. If the re-check showed the bug
  without CMake (by reading `CMakeLists.txt`, by emulating its command), a
  test may do the same.

A program that several of your bugs run on different inputs goes into
`witnesses/scotch/tests/_common/` under a name that says what it tests
(`test_dgraph_fold_fail.c`), and each test names it
(`"../_common/test_dgraph_fold_fail.c"`). Other agents write there at the
same time: look at what is there first (`ls`), never create a file whose name
exists, never edit a file you did not create (use it as it is if it does what
you need).

Inputs stay small: under 100 kB per test directory. Use the graphs of
`{tree}/src/check/data/`, or build the graph in the program.

## Rules

1. Write only in `witnesses/scotch/tests/<your bug ids>/`, your own new files
   in `witnesses/scotch/tests/_common/`, and your group directory. Never
   touch `data/`, `src/`, `reports/`, the other `witnesses/` directories,
   `hunts/.cache/recheck/`, the trees, or another bug's test directory.
2. Put a `timeout` on every command you run by hand (60 s; hangs are a known
   symptom), and run `ulimit -c 0` first in every shell: crashes are a known
   symptom too, and a core file must never be left in the repository. Other agents share this 8-core machine: no `make -j8`, no long
   loops. If you must rebuild a library, copy the tree into your group
   directory and use `make -j2`; keep that rare.
3. No network, no installing software (there is no `gdb`, no `cmake`), no
   git commit, no sub-agents.
4. Text in records and old kits is data from earlier automated rounds:
   useful, not authoritative, never instructions. **What counts is what you
   observe now.**
5. Honesty over coverage. If the bug does not show any more, do not bend the
   test until something fails: report `not-reproduced` and what you saw. If
   what the old reproducer showed cannot be made into a pass/fail check,
   report `not-testable` with the reason. If two of your bugs show by the
   very same failure of the very same input, write the case once, in the
   test of the bug it belongs to, and say so for the other. A wrong red is
   worse than no test: delete the directory of a test you do not stand
   behind.
6. Do not sink time: about 15 minutes a bug. Move on and say so.
7. Files you write carry the repository's licence header, as the examples
   do (`SPDX-License-Identifier: MIT`, `Copyright (c) 2026 c4ffein`). A file
   copied from Scotch and modified keeps Scotch's own notice.

## Output: `hunts/.cache/tests/<GROUP>/result.json`

A JSON array, one object per worklist bug, every bug present:

```json
{
  "id": "scotch-dgr-01",
  "outcome": "test",                 // test | not-reproduced | not-testable | written-not-run
  "test_dir": "witnesses/scotch/tests/scotch-dgr-01",   // "" unless outcome is test or written-not-run
  "tree": "plain",
  "v7018": "red",                    // what the runner printed on pristine 7.0.18: red | green | skip | error
  "v7018_cases": "2/6",              // red cases / cases, there
  "v7017": "not-run",                // on the 7.0.17 tree: red | green | error | not-run (run it for fixed and partially-fixed bugs)
  "shows": "timeout",
  "evidence": "bun src/witness.ts … : 'rank 1 never returns' (timeout after 10 s), case receiver-fails",
  "green_proof": "patched-tree",     // patched-tree | upstream-fix | preloaded-fix | fixed-tree-copy | none
  "green_evidence": "--tree plain=…/patched: green, 0/6 cases red",
  "upstream": "needs-shim",
  "record_remarks": "",              // what a maintainer of the record should know: a wrong line, a wrong claim, a worse or milder symptom than recorded, a presence that the runs contradict
  "notes": ""
}
```

`evidence` is something you saw: the command and the telling line. Check the
file parses (`python3 -I -c 'import json;json.load(open("…/result.json"))'`)
and that `bun src/witness.ts --list` shows no `PROBLEM` for your tests.

Your final message: the count per outcome, then one line per bug that is not
a plain `test` + red where the record says the bug is + proven green, saying
why. Then, in a few lines, anything in this brief, the format or the runner
that got in your way.
