#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# ref_ghostty.fetch.sh — fetch and build what ref_ghostty.c links against:
# libghostty-vt, the terminal emulation core of Ghostty, as a static library
# with its C headers.
#
# Usage:
#   hunts/terminals/ref_ghostty.fetch.sh
#
# Everything lands under the gitignored hunts/.cache/terminals/ (or
# $TERMINALS_DIR):
#   zig-<arch>-linux-<version>.tar.xz   the Zig toolchain, sha256-checked
#   zig-<arch>-linux-<version>/         ... unpacked
#   ghostty@<sha12>/                    Ghostty at the pinned commit (shallow)
#   ghostty-vt@<sha12>/                 the install prefix: include/, lib/
#   zig-cache/                          Zig's global cache (not ~/.cache/zig)
# Each step is skipped when its result is already there, so a second run only
# prints the path.  Needs curl, git, tar with xz, sha256sum and network; no
# root.  A first run downloads ~60 MB + ~150 MB and builds for ~5 minutes on
# 8 cores; the directory ends up at ~1.2 GB.
#
# Only the VT library is built (-Demit-lib-vt), never the Ghostty app.
#
# stdout is one line, the path of the static library; progress goes to
# stderr.  The headers are next to it:
#   lib=$(hunts/terminals/ref_ghostty.fetch.sh)
#   prefix=$(dirname "$(dirname "$lib")")
#   cc -DGHOSTTY_STATIC -I"$prefix/include" ... ref_ghostty.c "$lib"

set -eu

# Ghostty's build accepts any 0.17.x at or above build.zig.zon's
# minimum_zig_version (0.17.0 at this commit); 0.17.1 is what its own flake,
# flatpak and snap build with.  The sha256 is the x86_64-linux tarball's.
ZIG_VERSION=0.17.1
ZIG_SHA256=3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a
# Tag vt-1.0.2 (libghostty-vt 1.0.2).
GHOSTTY_SHA=573c4a21e02311ae87844af26b6a7a179f82858e
GHOSTTY_URL=https://github.com/ghostty-org/ghostty
GHOSTTY_OPTIMIZE=ReleaseFast
BUILD_TIMEOUT=1500

say () { echo "ref_ghostty.fetch: $*" >&2; }
die () { say "$*"; exit 1; }

here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
terminals=${TERMINALS_DIR:-$(CDPATH='' cd -- "$here/.." && pwd)/.cache/terminals}
mkdir -p "$terminals"
terminals=$(CDPATH='' cd -- "$terminals" && pwd)

arch=$(uname -m)
[ "$(uname -s)" = Linux ] && [ "$arch" = x86_64 ] ||
  die "ZIG_SHA256 is pinned for x86_64 Linux only; add the sha256 of zig-$arch-... to run here"

sha12=$(printf '%s' "$GHOSTTY_SHA" | cut -c1-12)
zig_name=zig-$arch-linux-$ZIG_VERSION
zig_tar=$terminals/$zig_name.tar.xz
zig=$terminals/$zig_name/zig
src=$terminals/ghostty@$sha12
prefix=$terminals/ghostty-vt@$sha12
lib=$prefix/lib/libghostty-vt.a
stamp=$prefix/.ref-ghostty-built
stamp_want="zig=$ZIG_VERSION ghostty=$GHOSTTY_SHA optimize=$GHOSTTY_OPTIMIZE cpu=baseline"

# One run at a time: two test Makefiles may ask for the library at once.
if command -v flock >/dev/null 2>&1; then
  exec 9>"$terminals/ghostty.lock"
  flock 9
fi

# 1. Zig.
if [ ! -x "$zig" ]; then
  if [ ! -f "$zig_tar" ]; then
    say "downloading Zig $ZIG_VERSION"
    curl -fsSL -o "$zig_tar.part" "https://ziglang.org/download/$ZIG_VERSION/$zig_name.tar.xz"
    mv "$zig_tar.part" "$zig_tar"
  fi
  got=$(sha256sum "$zig_tar" | cut -d' ' -f1)
  [ "$got" = "$ZIG_SHA256" ] ||
    die "sha256 of $zig_tar is $got, expected $ZIG_SHA256 (delete it to download again)"
  say "unpacking Zig"
  rm -rf "$terminals/$zig_name.tmp" "$terminals/$zig_name"
  mkdir "$terminals/$zig_name.tmp"
  tar -xJf "$zig_tar" -C "$terminals/$zig_name.tmp"
  mv "$terminals/$zig_name.tmp/$zig_name" "$terminals/$zig_name"
  rmdir "$terminals/$zig_name.tmp"
fi
[ "$("$zig" version)" = "$ZIG_VERSION" ] || die "$zig is not Zig $ZIG_VERSION"

# 2. Ghostty, one commit.
if [ ! -d "$src/.git" ]; then
  say "fetching Ghostty $sha12"
  rm -rf "$src.tmp" "$src"
  git init -q "$src.tmp"
  git -C "$src.tmp" remote add origin "$GHOSTTY_URL"
  git -C "$src.tmp" fetch -q --depth 1 origin "$GHOSTTY_SHA"
  git -C "$src.tmp" -c advice.detachedHead=false checkout -q --detach FETCH_HEAD
  mv "$src.tmp" "$src"
fi
[ "$(git -C "$src" rev-parse HEAD)" = "$GHOSTTY_SHA" ] || die "$src is not at $GHOSTTY_SHA"

# 3. libghostty-vt.  Zig downloads the few packages the library needs into
# its global cache on the first build.
if [ ! -f "$lib" ] || [ "$(cat "$stamp" 2>/dev/null)" != "$stamp_want" ]; then
  say "building libghostty-vt ($GHOSTTY_OPTIMIZE; about 5 minutes the first time)"
  rm -rf "$prefix"
  ZIG_GLOBAL_CACHE_DIR=$terminals/zig-cache
  export ZIG_GLOBAL_CACHE_DIR
  run=
  if command -v timeout >/dev/null 2>&1; then run="timeout $BUILD_TIMEOUT"; fi
  (
    cd "$src"
    $run "$zig" build -Demit-lib-vt -Demit-xcframework=false \
      -Doptimize="$GHOSTTY_OPTIMIZE" -Dcpu=baseline --prefix "$prefix" >&2
  ) || die "zig build failed"
  [ -f "$lib" ] || die "the build did not install $lib"
  printf '%s\n' "$stamp_want" >"$stamp"
fi

echo "$lib"
