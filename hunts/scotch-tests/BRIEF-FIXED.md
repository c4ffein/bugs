<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

<!-- As given to the agents on 2026-12-07; paths are those of that day. -->

# Write the regression test of each bug of your worklist (Scotch, fixed upstream)

Read `hunts/.cache/tests/BRIEF-CONVERT.md` first: everything in it holds here
(paths, the format, the rules, the kinds of tests, `result.json`), except
what this page changes. Read `witnesses/scotch/tests/README.md` too.

Each bug of your worklist is a recorded defect of Scotch that **upstream has
fixed**: 7.0.18 does not have it. Nobody wrote a test for it. Your job, for
each: the **regression test of upstream's fix**: a test that is

- **red on the last release that has the bug**, for the bug's own reason;
- **green on pristine 7.0.18** (`hunts/.cache/infra18`), and on every
  release after the fix that you have a tree of.

That pair is the proof (`green_proof` = `upstream-fix`): no patched tree, no
preloaded fix here.

## Which release has the bug

`worklist.json` gives, per bug: `presence_7017`, `first_seen`, `fixed_in`
(often empty), `existing` reproducers, and `hint`, my reading of the record:

- `red-on-7.0.17`: the record says 7.0.17 has it. Tree:
  `hunts/.cache/infra17/asan` (the only 7.0.17 build, ASan + UBSan, 32-bit
  `SCOTCH_Num`; give it to the runner as whatever flavour the test asks for).
- `red-on-7.0.16`: fixed by 7.0.17. Trees of **7.0.16**:
  `hunts/.cache/infra16/asan` and `hunts/.cache/infra16/plain`, built like
  the 7.0.18 ones. The test must also be green on `hunts/.cache/infra17/asan`.
- `find-the-release`: the record does not say, or names an older release
  (`fixed_in = "7.0.12"`: the last release with the bug is 7.0.11). Find the
  fix: `git -C hunts/.cache/scotch log --oneline v7.0.10..v7.0.18 -- <file>`
  and `git -C hunts/.cache/scotch show <commit>` (that checkout has every tag
  from v7.0.2 to v7.0.18; **read only**: no checkout, no worktree, no
  branch). If the bug is in 7.0.16 or 7.0.17, use those trees. If it is
  older, build the release before the fix in your group directory:

  ```sh
  G=hunts/.cache/tests/<GROUP>; mkdir -p $G/trees
  git -C hunts/.cache/scotch archive --prefix=v7.0.11-asan/ v7.0.11 | tar -x -C $G/trees
  cp hunts/.cache/infra18/asan/src/Makefile.inc $G/trees/v7.0.11-asan/src/Makefile.inc     # or plain/
  (cd $G/trees/v7.0.11-asan/src && timeout 900 make scotch ptscotch esmumps > ../build.log 2>&1; echo rc=$?)
  ```

  No `-j` (the Makefiles race). One such build takes a few minutes; build a
  release once and use it for all your bugs that need it; build only the
  flavour you need. If an old release does not build here within 15 minutes
  of your effort, report `written-not-run` with the error, and still check
  the test is green on 7.0.18.

`bun src/witness.ts <id> --tree asan=<tree> --tree plain=<tree> --build <dir> -v`
runs a test on any tree.

## What changes in the test

- The right behaviour is what the fixed releases do: assert that, on an
  input that the buggy release gets wrong.
- The program must build against both the buggy release and 7.0.18. If the
  routine or its prototype changed in between, keep to what both have, or
  write a `check.sh` that looks at the tree.
- A defect of a debug build (`SCOTCH_DEBUG_…`), of the build system, of a
  message, of the manual: as BRIEF-CONVERT.md says (a `check.sh`).
- If upstream's fix changed the behaviour in a way the record did not expect
  (the title says "fixed" but 7.0.18 still fails your test), do not bend the
  test: say so in `record_remarks`; the cases that are still red stay red.
- If the record's "bug" cannot be observed in any release you can build
  (the fix is a refactoring, the symptom needs a platform this machine is
  not), report `not-testable` with what you saw.

## `result.json`

As in BRIEF-CONVERT.md, with these fields in place of `v7017`:

```json
  "red_on": "7.0.16",                                  // the release you saw it red on
  "red_tree": "hunts/.cache/infra16/asan",             // the tree given to the runner for that
  "red_cases": "2/3",
  "v7017": "green",                                    // red | green | not-run
  "v7018": "green", "v7018_cases": "0/3",
  "green_proof": "upstream-fix",
  "fix_commit": "1a2b3c4 (v7.0.17)",                   // upstream's fix, when you found it
```

`record_remarks`: what the runs say of each release (the record's presence
table may be incomplete or wrong), and anything else a maintainer of the
record should know.
