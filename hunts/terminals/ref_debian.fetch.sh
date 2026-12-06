#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# ref_debian.fetch.sh — tmux, libvterm, and xterm with the X server it needs
# (Xvfb: no screen, no hardware), without root: download Debian's packages,
# check their sha256, unpack them under
# hunts/.cache/terminals/debian/ ($TERMINALS_DIR for another place).  Pinned versions, so two machines
# compare against the same tmux and the same xterm.  With root,
# `apt install tmux libvterm-dev xterm xvfb` does the same and the Makefile
# finds those instead.
#
# Idempotent.  Writes three wrappers next to the prefix, tmux.sh, xterm.sh
# and xvfb.sh (what HEGEL_TMUX, HEGEL_XTERM and HEGEL_XVFB should be), and
# prints their paths.
#
# amd64 / Debian 13 (trixie) packages: they need trixie's base libraries
# (libc, libevent, libsystemd, libtinfo, libselinux, libaudit, zlib, expat,
# bz2, brotli, ...), which a Debian 13 system has.  The X libraries are all
# in the list.  Debian drops a superseded version from its pool: when a
# download fails, take the path and sha256 of the current one from the
# Packages index, or the old file from snapshot.debian.org.

set -eu

MIRROR=${DEBIAN_MIRROR:-https://deb.debian.org/debian}
HERE=$(CDPATH= cd "$(dirname "$0")" && pwd)
DEST=${TERMINALS_DIR:-$(CDPATH= cd "$HERE/.." && pwd)/.cache/terminals}
PFX="$DEST/debian"

# <pool path> <sha256>
# tmux 3.5a and libvterm 0.3.3; xterm 398 and Xvfb 21.1.16 with xkbcomp, the
# keymap data and every X library the three link.
PACKAGES="
pool/main/t/tmux/tmux_3.5a-3_amd64.deb e6b6aa51780044e2c4a0e618c33f832b70ec80caa30303e6c254a0c851b5af78
pool/main/j/jemalloc/libjemalloc2_5.3.0-3_amd64.deb e7d64919e620e8ea46960104efe1e9c977d751e5b610a5d89b0b51aeae9530d7
pool/main/libv/libvterm/libvterm0_0.3.3-3+b1_amd64.deb 91886654a1d1e157e3a43c085048ffe23a255fe25211b2e7d781b38f69a1f911
pool/main/libv/libvterm/libvterm-dev_0.3.3-3+b1_amd64.deb bc9345ef6a2e9ae9ec255588c79d563ab63dd0009b2a6b0a25a841f09e55facb
pool/main/x/xterm/xterm_398-1_amd64.deb 633a43579b5d5445472fb01f897c10b33976ea27f54384848415cb706e74d381
pool/main/x/xorg-server/xvfb_21.1.16-1.3+deb13u4_amd64.deb 893d87bf159b6de077a929fc796a73c39f837d45310b2076e3eeebebb80552b6
pool/main/x/x11-xkb-utils/x11-xkb-utils_7.7+9_amd64.deb 745e29c79bb435d057cdbf8bb59a35fa33e818e566cb754674f44d381ccd4317
pool/main/x/xkeyboard-config/xkb-data_2.42-1_all.deb 196ff18533382f64e057ea49df2bb486bd4275a4cc0917361edb560b8756dada
pool/main/f/fontconfig/libfontconfig1_2.15.0-2.3_amd64.deb 7ae91ec59857cc8e375eb2bdd371a4a69daea38f7787d06d474a847867d852b1
pool/main/f/freetype/libfreetype6_2.13.3+dfsg-1+deb13u2_amd64.deb b57a449c874f2cc126a48149daa27b8d1a8935fbf1609ccfe28ca1610d00ee29
pool/main/libf/libfontenc/libfontenc1_1.1.8-1+b2_amd64.deb 49f7330e1bbe3f48946fee5c07870df660374f9f77b378840d6edf1a3b3444cd
pool/main/libg/libglvnd/libgl1_1.7.0-1+b2_amd64.deb 87fa2f6e5abaed4ed385fac879c8dd735af719ee2300222d901793c66e041678
pool/main/libg/libglvnd/libglvnd0_1.7.0-1+b2_amd64.deb 887f74008166549ce9e100c906aa937e95d6e5ce1c8d86efe8c95fd953359b9c
pool/main/libg/libglvnd/libglx0_1.7.0-1+b2_amd64.deb 2721fdca0fe3bd963cb39482eabc253af52b88f4a7f6dbb69e475549daf5af3b
pool/main/libi/libice/libice6_1.1.1-1_amd64.deb 38185997162793b5dfb768644badc57852879784a2f9d83c6c4e47efa5e36698
pool/main/libp/libpng1.6/libpng16-16t64_1.6.48-1+deb13u6_amd64.deb 0f8034d1c2547760430c81e8d87e5d6acd533a3493c80cf76dbecd0343b6773c
pool/main/libs/libsm/libsm6_1.2.6-1_amd64.deb 03038b3002e6f44322554e335d60d8ff87acfcf2e21c904b6866610a9913ee00
pool/main/libu/libunwind/libunwind8_1.8.1-0.1_amd64.deb db21a86dd05c93413f0ef36282a9c64d32410d240f332273a53be1408bec1f62
pool/main/libu/libutempter/libutempter0_1.2.1-4_amd64.deb e0b2cac30eca88d6297c8fae18dcc5890ab61bf6e9a6321a975da31daf48e79e
pool/main/libx/libx11/libx11-6_1.8.12-1_amd64.deb b5a3fd3bf8c8fd0364bfb9bea00dcba7fc301229bd02dded084632d31f5b0fb3
pool/main/libx/libxau/libxau6_1.0.11-1_amd64.deb 689a9f0e0ba3e2c65431f864871e303ee904de69dd28abfc462663fae030227f
pool/main/libx/libxaw/libxaw7_1.0.16-1_amd64.deb e79f3ab51ecbbfd3414a0568a8947ac59a29c30d631e6c7b6e07ea46e688c047
pool/main/libx/libxcb/libxcb1_1.17.0-2+b1_amd64.deb 5c222a72d11b866447da31693254f738430726e3e065a384e82687b2fd2f978b
pool/main/libx/libxdmcp/libxdmcp6_1.1.5-1_amd64.deb 0740dc760916b2008b45417a42a8fd7dd5de370fb57d31373f15034cda8acf0b
pool/main/libx/libxext/libxext6_1.3.4-1+b3_amd64.deb fc618ec40465e5ce48622606299cb47833efc3fb235ba15543b81f850722f443
pool/main/libx/libxfont/libxfont2_2.0.6-1+deb13u1_amd64.deb 79a7f56e4a0c7b1defa706c7b1f3076f7d80aaeea9de253b2a87406253319681
pool/main/libx/libxinerama/libxinerama1_1.1.4-3+b4_amd64.deb 49d4e1628960407b8be2880a42428e7629801715a8a5697d42c0b0ca0a479911
pool/main/libx/libxkbfile/libxkbfile1_1.1.0-1+b4_amd64.deb 989b61e0eb7f1f99d0e969a5957e9a857a95941d5c0e86d5e2b502008b4ac28e
pool/main/libx/libxmu/libxmu6_1.1.3-3+b4_amd64.deb cfdf1dee8f9abd87f503222fc8b04a30ce820fb1255247b7c3a28ff9c244431a
pool/main/libx/libxpm/libxpm4_3.5.17-1+deb13u1_amd64.deb d2f8933b552e7a282bbc32bc7545628195c4a3692a20ad0e232cc5fee9130790
pool/main/libx/libxrender/libxrender1_0.9.12-1_amd64.deb 9d042dfd5e613be1e02e6ddd0c5c4adef19c5eb08f6db838c2eba672c496dca4
pool/main/libx/libxt/libxt6t64_1.2.1-1.2+b2_amd64.deb a1f4557c03113681ee24863495adc244cecec95fe3ab7256ce76e87320157300
pool/main/n/nettle/libnettle8t64_3.10.1-1_amd64.deb 1b03d4a9cd9c8143ba50fe6396f36937e901a317d492d179f4596862c1731cfe
pool/main/p/pixman/libpixman-1-0_0.44.0-3_amd64.deb 3862c87596f6b4b60fc916395fd69aa10af28a875a8e5c081a8cf30ddd120bd6
pool/main/x/xft/libxft2_2.3.6-1+b4_amd64.deb 0226da7b9186ab7a9f78efcbbefa7ce3b3b398745e1909e124a3d58471fa0edc
"

[ "$(dpkg --print-architecture 2>/dev/null)" = amd64 ] || {
  echo "ref_debian.fetch.sh: amd64 Debian packages only; install tmux, libvterm-dev, xterm and xvfb yourself" >&2
  exit 1
}

mkdir -p "$DEST/debs" "$PFX"
echo "$PACKAGES" | while read -r path sum; do
  [ -n "$path" ] || continue
  case "$path" in "#"*) continue ;; esac
  deb="$DEST/debs/$(basename "$path")"
  stamp="$PFX/.unpacked-$sum"
  [ -f "$stamp" ] && continue
  [ -f "$deb" ] || curl -sSfL --max-time 300 -o "$deb" "$MIRROR/$path"
  echo "$sum  $deb" | sha256sum -c --quiet - || { rm -f "$deb"; exit 1; }
  dpkg -x "$deb" "$PFX"
  : > "$stamp"
done

LIBDIR="$PFX/usr/lib/x86_64-linux-gnu"
LIBS="LD_LIBRARY_PATH=\"$LIBDIR\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}\""

# Xvfb looks for xkbcomp in /usr/bin only: see xvfb_xkb_shim.c.
SHIM="$PFX/xvfb_xkb_shim.so"
if [ ! -f "$SHIM" ] || [ "$HERE/xvfb_xkb_shim.c" -nt "$SHIM" ]; then
  "${CC:-cc}" -O2 -shared -fPIC -o "$SHIM" "$HERE/xvfb_xkb_shim.c" -ldl
fi

# wrapper <file> <program> <command line>
wrapper() {
  {
    echo "#!/bin/sh"
    echo "# Generated by hunts/terminals/ref_debian.fetch.sh: Debian's $2, with the"
    echo "# libraries unpacked next to it."
    echo "$3"
  } > "$DEST/$1"
  chmod +x "$DEST/$1"
}
wrapper tmux.sh tmux "$LIBS exec \"$PFX/usr/bin/tmux\" \"\$@\""
wrapper xterm.sh xterm "$LIBS exec \"$PFX/usr/bin/xterm\" \"\$@\""
wrapper xvfb.sh Xvfb "$LIBS HEGEL_XKB_BINDIR=\"$PFX/usr/bin\" LD_PRELOAD=\"$SHIM\" exec \"$PFX/usr/bin/Xvfb\" -xkbdir \"$PFX/usr/share/X11/xkb\" \"\$@\""

"$DEST/tmux.sh" -V >&2
"$DEST/xterm.sh" -version >&2
echo "$DEST/tmux.sh"
echo "$DEST/xterm.sh"
echo "$DEST/xvfb.sh"
