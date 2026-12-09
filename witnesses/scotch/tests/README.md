<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# Scotch test witnesses

One directory per bug, named by the bug's id. In it, a test in the style of
Scotch's own `src/check/`, and a `test.toml` that says how to run it.

**The test fails while the bug is there and passes once it is not.** Nothing
else is asked of a reader: no transcript to interpret.

```sh
bun run witness --list                                   # every test, what it needs
bun run witness --trees <root>                           # all of them; <root> holds asan/ asan64/ plain/ tsan/
bun run witness scotch-cor-04 --trees <root> -v          # one, with its commands and output
bun run witness --tree asan=<a patched tree> --expect green
bun run witness --trees <root of 7.0.18 trees> --at 7.0.18   # each test against what its bug's record says of that version
bun run witness scotch-cor-04 --trees <root> --preload fix.so   # with a library loaded over the tree's: a fix to try
```

A tree is an upstream checkout built with its Makefiles (`src/Makefile.inc`,
`include/`, `lib/`, `bin/`). The four flavours differ by `Makefile.inc`:
`asan` (`-fsanitize=address,undefined`, 32-bit `SCOTCH_Num`), `asan64` (the
same with `-DINTSIZE64`), `plain` (no sanitizer), `tsan`
(`-fsanitize=thread`). `--tree <flavour>=<path>` points one flavour at any
tree, and `--tree <path>` all of them, which is how a fix or another release
is checked.
`bun run trees <dest>` (`src/trees.ts`) builds the trees these tests were
written on.

The runner prints one line per bug: `red` (the bug shows), `green`, `skip`,
`no-tree` (no tree of the flavour the test needs) or `error` (the test itself
does not build or its `test.toml` is wrong), and one line per case, with the
sanitizer's line or the last line the case printed. The runner never writes
in a tree, and a test must not either: a script that builds copies what it
builds into its working directory.

## A test directory

```
witnesses/scotch/tests/scotch-cor-04/
  test.toml
  sub_dup.tgt …               its inputs
witnesses/scotch/tests/_common/
  test_arch_load_reject.c     the test program, as it could sit in src/check/
```

`test.toml`:

| Field | |
|---|---|
| `bug` | the bug's uuid. The directory name is the bug's id; the runner checks the two agree |
| `title` | what the test checks, as a statement that is true once the bug is fixed |
| `tree` | the flavour that shows the bug: `asan`, `asan64`, `plain`, `tsan`. `plain` whenever no sanitizer is needed to see it |
| `shows` | how the bug shows on that tree: `exit` (the test's own check fails), `sanitizer`, `signal` (a crash), `timeout` (a hang) |
| `upstream` | whether the test could go into `src/check/` as it is: `fits`; `needs-sanitizer` (it passes on a normal build even with the bug); `needs-shim` (it needs a preloaded library); `no` (a script, or it looks at sources) |
| `sources` | the C files of the test program, `{test}` in the cases. Compiled as `src/check/Makefile` compiles a test: the tree's compiler, `CFLAGS` and `LDFLAGS`, `-I<tree>/include`, `-lscotch -lscotcherr`. Leave out for a test that is only a script |
| `[program]` | instead of `sources`, when the test needs several programs: `name = ["file.c"]` for each, `{name}` in the cases |
| `mpi` | number of processes. Above 0 the program is compiled as upstream's `ptcheck` compiles one (the tree's MPI compiler, `-DSCOTCH_PTSCOTCH`), linked with `-lptscotch -lscotch -lptscotcherr`, and run under `mpirun --oversubscribe -np <mpi>` |
| `internal` | `true` when the test includes libscotch's internal headers, written as upstream's tests do: `#include "../libscotch/module.h"` |
| `libs` | extra libraries, by name: `"scotchmetisv5"`, `"esmumps"`… |
| `preload` | C files built as shared objects and `LD_PRELOAD`ed into the command of each case, not into `mpirun`: an allocation-failure shim, `"../_common/fishim.c"` unless the test needs its own. A case whose command is `sh` is not preloaded into: its script finds the list in `$WITNESS_PRELOAD` |
| `leaks` | `true` to turn LeakSanitizer on, for a bug that is a leak |
| `timeout` | seconds per case, 20 by default |
| `[[case]]` | one run: `name`, `cmd` (a list, never a shell string), and optionally `env`, `mpi`, `timeout`. `mpi = 0` in a case of a parallel test runs its command without `mpirun` (a script that starts it itself) |

In `cmd` and `env`: `{test}` (or the name of a `[program]`) is the built
program, `{dir}` the test directory, `{tree}` the Scotch tree, `{tmp}` a
fresh directory, which is also the working directory of the case.

A program that the tests of several bugs run on different inputs is in
`_common/` and named from there (`"../_common/test_arch_load_reject.c"`), as
one program of `src/check/` serves several `check_` targets.

`_common/fishim.c` makes one allocation of the Scotch libraries fail, so
that a test can check what a routine does when memory runs out. A test
program includes `../_common/fishim.h` and calls `fiArm (n)` before the call
under test and `fiDisarm ()` after it: the `n`-th allocation in between
(from 0) fails. Looping on `n` until `fiDisarm ()` says nothing failed makes
every allocation of the call fail in turn, whatever their number in a given
version (`scotch-ps-cor-3` does this). For a command-line tool, or for one
process of a parallel run, the environment does it: `FI_ARM=1`, `FI_NTH=<n>`,
`FI_RANK=<rank>`. `FI_FROM=<name>` counts only the allocations whose
`malloc ()` is called by a routine whose name contains it
(`FI_FROM=vmeshSeparateFm`, `FI_NTH=0`: the first one of that routine fails,
wherever it comes in the run), and `FI_FOR=<name>` those made for such a
routine, by its own `malloc ()` or through `memAllocGroup ()`.
`FI_LOG=1` prints every allocation it counts. Counted are the allocations
made by the Scotch libraries and by a library preloaded over them (a fix),
not those of the test program or of the MPI library. It works on every flavour of tree; with
`leaks = true` on an `asan` tree, what a failure leaves allocated is
reported.

A case is green on exit 0, skipped on exit 77 (it cannot run here), red on
anything else: another exit code, a sanitizer report, a signal, the timeout.
The test is red when any case is. UBSan runs with `halt_on_error=1`.

## Rules for a test

1. **Test the right behaviour, not the bug.** Write what upstream would want
   in its suite: "an invalid file is rejected", "the returned diameter is the
   longest shortest path". Never assert the faulty output.
2. **Red for the bug's own reason.** On a tree with the bug, the red case
   must show the defect of the record (its file and line in a sanitizer
   report, the wrong value in the message). A test that fails for another
   reason proves nothing.
3. **Green without the bug.** Checked on a patched tree when our series has a
   fix; otherwise by the smallest local fix you can load over the library
   (`--preload`). The run that wrote the test says which and keeps the fix:
   `hunts/scotch-tests/runs/<date>/results.toml` and `fixes/`.
4. **One bug per test.** A case that is red because of another bug belongs to
   that bug's test.
5. **Cases** are inputs that upstream fixed, or could fix, separately. A
   partial fix then reads as "2 of 6 cases red". Keep the cases a release
   fixed: they are the regression test.
6. **Small and deterministic.** Seconds, no network, no random seed left
   free, files written only in the working directory.
7. **Upstream's C.** `SCOTCH_errorProg (argv[0])`, `SCOTCH_errorPrint` then
   `exit (EXIT_FAILURE)`, `exit (EXIT_SUCCESS)` at the end, the public API
   unless the defect is out of its reach.
8. **A script when C cannot reach it** (a command-line tool, the build
   system, the manual): `cmd = ["sh", "{dir}/check.sh", "{tree}"]`, same exit
   codes, `upstream = "no"`.

The bug's record names its test with a witness:

```toml
[[witness]]
kind = "test"
path = "witnesses/scotch/tests/scotch-cor-04"
```
