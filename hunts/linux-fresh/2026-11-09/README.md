<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein
     Part of hegel-c — see hegel/LICENSE for terms. -->

# Fresh hunt, 2026-11-09

Linux **v7.4-rc2** (`7475ea8b5`, 2026-11-08), the whole tree, cloned shallow
into `inspiration/targets/linux-fresh@v7.4-rc2/` (gitignored). Agents wrote
hegel-c property tests for modules drawn **at random** from every directory
holding a `.c` file (`candidates.txt`, 3,459 entries), with nothing compiled
or run while writing. Fresh start: the agents saw no earlier hegel-c Linux
work (no pins, corpus, run log or bug tracker).

| Path | What |
|---|---|
| `BRIEF.md` | the brief every agent followed |
| `pick.py` | the random draw (`random.SystemRandom`), the only program agents ran |
| `candidates.txt` | the pool |
| `claims/` | one file per claimed module (first claim wins) |
| `tests/<slug>/` | one module: a Makefile (`all`, `test`), shims, `test_*.c` |
| `wiki/modules/<slug>.toml` | per module: what it is, functions, every test and its property, suspects, skips |
| `wiki/agents/<id>.toml` | per agent: its draws, skips, the sub-agents it spawned |
| `wiki/index.toml` | the lead's index of agents and modules |
| `Makefile` | the night run: `make -C fresh-hunt-2026-11-09 night` |

Rebuild the kernel checkout elsewhere with
`git clone --depth 1 --branch v7.4-rc2 https://github.com/torvalds/linux.git`
and pass `KERNEL=<path>` to the module Makefiles.
