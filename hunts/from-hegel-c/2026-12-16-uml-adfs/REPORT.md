<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# Three reports in fs/adfs, met while replaying a fixed bug on User-Mode Linux

Written 2026-12-16 in the hegel container, for intake in c4ffein/bugs. The
runs are of 2026-12-14. Nothing was reported upstream and no record exists.

## How they were found

hegel-c `experiments/uml/` (committed: c4ffein/hegel-c `8a6455c`) boots a
User-Mode Linux kernel once per test case on a generated filesystem image
and judges how the process ended. Its second target was `fs/adfs`, upstream
fix `dd9d3e16c2d5` ("fs/adfs: validate nzones in adfs_validate_bblk()"): red
without the fix, green with it. **That bug is fixed upstream and is not a
finding here.**

The kernel *with* that fix was not green: it showed three other reports.
The harness lists them as known so that the target's verdict stays about the
target (`other_bugs` in `experiments/uml/test_uml_adfs.c`). They are the
three findings. `experiments/uml/README.md`, section "Three more reports on
the fixed kernel", is the longer account.

## Setup

| | |
|---|---|
| hegel-c | `8a6455c` (the runs were made on the same files, before that commit) |
| Engine | libhegel 0.53.5 |
| Kernel tree | `torvalds/linux` at `8c97a6ddc956` (2025-12; it reports itself as `6.19.0-rc1+`) plus `experiments/uml/adfs-fix-dd9d3e16c2d5.patch` (the upstream fix, unmodified) |
| Build | `ARCH=um`, `allnoconfig` + `experiments/uml/uml.config` + `adfs.config` (UBSAN on); the KASAN variant adds `uml-kasan.config`. GCC 14.2.0 (Debian 14.2.0-19), x86-64 |
| Kernels | `adfs-fixed` (reports A, B) and `adfs-fixed-kasan` (report C), under hegel-c's gitignored `inspiration/targets/uml/build/` |

To rebuild them from a hegel-c checkout: `make lib libhegel`, then
`make -C experiments/uml T=adfs fetch kernels` (and
`… kernels VARIANT=-kasan MEM=64M`): two shallow kernel fetches, about three
minutes a kernel.

## The witnesses

`images/` holds one image per finding (`SHA256SUMS` next to them). Each is
the image the run ended on, as the harness left it. `/init` of these kernels
(`experiments/uml/init.c`) mounts the block device as adfs, performs the
operations named by `hgl_ops` (`s` statfs, `l` list the root, `t` lstat its
entries, `r` read), and powers off. One boot by hand:

```sh
K=<hegel-c>/inspiration/targets/uml/build
(ulimit -c 0; cp images/adfs-log2bpmb-shift.img run.img
 TMPDIR=. $K/adfs-fixed/linux mem=32M ubd0=run.img hgl_fs=adfs hgl_ops=s \
   panic_on_warn=1 uml_dir=$PWD/ umid=a < /dev/null > boot.log 2>&1; echo "exit $?")
```

`panic_on_warn=1` makes a sanitizer report end the process (exit 134); a
clean boot prints `HGL done` and exits 0.

On another kernel the same images should need only a loop mount
(`mount -o loop,ro -t adfs`, then `stat -f` for B, `ls -l` for C). **That
was not tried**: every boot here was User-Mode Linux.

### A. `adfs-log2bpmb-shift` (possibly new)

- Image: the generator's smallest valid image (512-byte sectors, 8 KiB, no
  files) with two bytes changed: `0xdc5: 09 -> 29` (`log2bpmb` in the boot
  block's disc record, 9 -> 41) and `0xdff: f5 -> 16` (the boot block
  checksum, recomputed).
- Report, at mount:
  `UBSAN: shift-out-of-bounds in fs/adfs/adfs.h:194:7`,
  `shift exponent 32 is too large for 32-bit type 'unsigned int'`.
- Reading of the cause (from the source, not from a fix): `adfs_read_map()`
  computes `s_map2blk = log2bpmb - log2secsize` and `signed_asl()` shifts a
  `u32` by it; `adfs_checkdiscrecord()` never looks at `log2bpmb`. 41 - 9 =
  32 is the smallest shift that overflows.
- Run: `logs/hegel-run-shift.log` (seed 11, 3000 cases, every known report
  un-listed with `HGL_UML_ALL=1`): first failure at boot 171, shrunk to that
  one field. By hand on the image: 3 of 3 boots (`logs/boot-shift.log`).
- Upstream: no report or patch naming `log2bpmb` or this shift turned up in
  four web searches of the kernel list archives on 2026-12-14. That is an
  absence in a short search, **not** a search of lore.

### B. `adfs-statfs-div-zero` (known upstream, no merged fix found)

- Image: the smallest valid image with `0x15: 20 -> 00` (`disc_size` in the
  map's copy of the disc record, 8192 -> 0) and `0x0: 53 -> 73` (the map
  checksum, recomputed).
- Report, at `statfs` after a successful mount:
  `UBSAN: division-overflow in fs/adfs/super.c:187:55`, `division by zero`,
  under `adfs_statfs`.
- Run: `logs/hegel-run-div-zero.log` (seed 11, 3000 cases, B alone
  un-listed): first failure at boot 1397, shrunk to that one field. By hand:
  3 of 3 boots (`logs/boot-div-zero.log`).
- Upstream: "[PATCH] adfs: reject disc records smaller than one filesystem
  block" (June 2026, <https://lkml.iu.edu/2606.0/11626.html>) is this
  division; the maintainer turned down v2 as too narrow a check
  (<https://lkml.iu.edu/2606.3/08502.html>, 2026-06-29).

### C. `adfs-map-endbit-oob-read` (known upstream, no fix found)

- Image: 98 KiB, 512-byte sectors, two files, with three fields changed
  (`map.lowsector 1 -> 0`, `boot.lowsector 1 -> 0`, `boot.log2bpmb 11 -> 0`)
  and both checksums recomputed. **Not minimal**: the failure comes and goes,
  and the shrink stopped there (`caveat: nondeterministic failure, confirmed:
  failed 18 of 20 replays`). The agent that built the target reported that
  `log2bpmb 11 -> 0` alone, on a 96 KiB image with 1024-byte sectors and
  operation `l`, reports in 5 of 5 boots; that image was not kept.
- Report, on the KASAN kernel (`mem=64M`, `hgl_ops=t hgl_rw=1`):
  `BUG: KASAN: use-after-free in _find_next_bit+0xd8/0x110`,
  `Read of size 8 … by task init/1`.
- Reading of the cause: `adfs_map_layout()` ends with
  `dm[nzones - 1].dm_endbit = 32 + size` (`size = disc_size >> log2bpmb`)
  with no bound against the map block, and a lookup scans the map up to it.
  KASAN speaks only when the memory behind the buffer is a freed page, hence
  the title "use-after-free" for an out-of-bounds read.
- Run: `logs/hegel-run-oob-read-kasan.log` (seed 1, 2000 cases, C alone
  un-listed): first failure at boot 712. By hand on the image: 4 of 5 boots
  report (`logs/boot-oob-read-kasan.log`; the silent one is
  `…-silent.log`). The kernel without KASAN prints
  `adfs: oversized fragment … at 0x14ad0-0x18a00`, returns `EIO` and passes
  (`logs/boot-oob-read-plain-kernel.log`).
- Upstream: "[BUG] adfs: use-after-free in _find_next_bit+0xe2/0x140 during
  getdents64()" (March 2026, <https://lkml.iu.edu/2603.1/00064.html>), same
  KASAN title and the same cause named in the follow-up.

## Who checked what

- Found, shrunk and first described by a subagent on 2026-12-14.
- Re-run by the session that writes this, the same day: the three hegel-c
  runs above, and the hand boots on the three images.
- **Not checked by anyone:** current upstream by running it ("the lines are
  still in master" rests on the subagent reading three raw files on
  2026-12-14); any fix; any kernel other than `8c97a6ddc956` + the nzones
  fix (the subagent saw A and B also on `dd9d3e16c2d5` itself, C only on the
  KASAN kernels of the older base); a non-UML kernel; lore.

## For the records

- `[[witness]]`: the images are standalone (they need a kernel with adfs
  and UBSAN, or KASAN for C). The hunt-test is
  `experiments/uml/test_uml_adfs.c` in hegel-c, with the commands above.
- `[[upstream_issue]]` for B and C: the two list threads.
- B and C were found by someone else first; A may have been too.
