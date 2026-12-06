<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein
     Part of hegel-c — see hegel/LICENSE for terms. -->

# Fresh hunt, 2026-11-30

Linux **v7.4-rc2** (`7475ea8b5`), the same full checkout as the 2026-11-09
hunt (`inspiration/targets/linux-fresh@v7.4-rc2/`, gitignored). Agents wrote
hegel-c property tests for kernel files **with nothing compiled or run**,
18:00-21:00 UTC. Fresh start: no agent saw earlier hegel-c Linux work (no
pins, corpus, run log, bug tracker, or the 2026-11-09 hunt).

What changed from 2026-11-09:

- **The pool is weighted toward code that runs in userspace.** A target is one
  `.c` file, scored by `pool.py` (logic density against entanglement with
  hardware, locking, VFS and socket objects), drawn with a fixed share per
  top-level directory. Files hegel-c already has tests for (`tests/irl/linux`,
  the 2026-11-09 hunt) are out of the pool. The 2026-11-09 draw was uniform
  over directories and landed 47 of 74 modules in `drivers/`.
- **Targets are assigned, not claimed.** The lead draws the queue once
  (`queue.txt`); each agent gets the next file. No picker, no claim files.
- **Every module is written, then reviewed.** A second agent plays compiler
  and sceptical maintainer (`REVIEW-BRIEF.md`): does every include and symbol
  resolve, can each test fail, would a failure be a kernel bug. It fixes in
  place and appends a `[review]` table to the module's wiki.
- **The build matches the kernel's dialect**: `-std=gnu11 -fno-strict-aliasing
  -fwrapv`, ASan + UBSan with UB ending the run, no alignment check.

| Path | What |
|---|---|
| `BRIEF.md` | the brief every writing agent followed |
| `REVIEW-BRIEF.md` | the brief every reviewing agent followed |
| `pool.py` | scores the tree and draws the queue (lead only, run once) |
| `pool.tsv` | every file that passed the floors, with its score |
| `queue.txt` | the draw, in the order agents took it |
| `tests/<slug>/` | one kernel file: a Makefile (`all`, `test`), shims, `test_*.c` |
| `wiki/modules/<slug>.toml` | per file: contract sources, every test and its property, suspects, skips, the review |
| `wiki/index.toml` | the lead's index: every target, who wrote and reviewed it, the outcome |
| `Makefile` | the night run: `make -C fresh-hunt-2026-11-30 night` |

`<slug>` is the target path without `.c`, `/` replaced by `__`.

Nothing here has been built. Expect broken builds on the first night run; a
red test is a lead, not a finding, until it is triaged against the kernel
source (shim artifact, impossible input, or bug) and rechecked on current
master.

Rebuild the kernel checkout elsewhere with
`git clone --depth 1 --branch v7.4-rc2 https://github.com/torvalds/linux.git`
and pass `KERNEL=<path>` to the module Makefiles.
