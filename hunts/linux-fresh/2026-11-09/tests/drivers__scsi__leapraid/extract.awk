# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# extract.awk — print ONE function definition from a kernel .c file, at
# build time, so a test can compile a static helper without the file's
# other 8000 lines (and without its source ever being copied into the repo).
#
#   awk -v fn=leapraid_build_mpi_sg -f extract.awk leapraid_func.c
#
# A definition starts on a column-0 line naming `fn(`, runs through a
# column-0 `{` and ends at the first column-0 `}`; a header that ends in
# `;` first is a prototype and is skipped.  Exit 1 if nothing was found.
BEGIN { state = 0; buf = ""; found = 0 }
state == 0 {
  if ($0 ~ ("^[A-Za-z_].*[ *]" fn "\\(")) {
    buf = $0 "\n"
    if ($0 ~ /;[ \t]*$/) { buf = ""; next }
    state = 1
  }
  next
}
state == 1 {
  buf = buf $0 "\n"
  if ($0 ~ /^\{/) { state = 2; next }
  if ($0 ~ /;[ \t]*$/) { state = 0; buf = "" }
  next
}
state == 2 {
  buf = buf $0 "\n"
  if ($0 ~ /^\}/) { printf "%s", buf; found = 1; exit 0 }
}
END { if (!found) exit 1 }
