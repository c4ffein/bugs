#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> template|intermediate    (run in a scratch directory)
#
# Reads the function suffix_fortran_file() of src/check/CMakeLists.txt,
# which makes a Fortran test source from its template in two custom
# commands, and expands its variables for the call
#   suffix_fortran_file(test_scotch_mesh_build_f.f90.in)
# as CMake does: ${src} is the argument, a variable set by
# get_filename_component() or set() in the function has its value, a
# variable that no CMake file of the tree sets is empty. Variables set
# elsewhere (the directories) are left as they are written.
#
#   template      every file of the source directory read by a command
#                 (${CMAKE_CURRENT_SOURCE_DIR}/<file> in its COMMAND) is
#                 listed in the DEPENDS of that command.
#   intermediate  no command has, as its dependency on what another
#                 command makes, only the name of a custom target: CMake
#                 then orders the two but never runs the command again
#                 when the file changes. The file itself must be listed.
#
# exit 0: fine; 1: the defect; 77: the function is not there.

tree=${1:?usage: check.sh <scotch tree> template|intermediate}
mode=${2:?usage: check.sh <scotch tree> template|intermediate}
rel=src/check/CMakeLists.txt

[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }
case $mode in template | intermediate) ;; *) echo "usage: check.sh <scotch tree> template|intermediate" >&2; exit 77 ;; esac

# The variables that the CMake files which lead to src/check set.
for f in CMakeLists.txt src/CMakeLists.txt $rel; do
  [ -f "$tree/$f" ] && grep -v '^[ 	]*#' "$tree/$f"
done | grep -o -E '(set|option|foreach)[ 	]*\([ 	]*[A-Za-z_][A-Za-z0-9_]*' | sed 's/.*([ 	]*//' | sort -u > globals.txt

awk -v mode="$mode" -v rel="$rel" -v arg="test_scotch_mesh_build_f.f90.in" '
  function keyword (t) {
    return (t ~ /^(OUTPUT|COMMAND|ARGS|DEPENDS|MAIN_DEPENDENCY|BYPRODUCTS|IMPLICIT_DEPENDS|WORKING_DIRECTORY|COMMENT|DEPFILE|JOB_POOL|VERBATIM|APPEND|USES_TERMINAL|COMMAND_EXPAND_LISTS|ALL|SOURCES)$/)
  }
  # Expands the variable references of one line of the function.
  function expand (s, num,   out, name, pos) {
    out = ""
    while ((pos = index (s, "${")) > 0) {
      if (pos > 1 && substr (s, pos - 1, 1) == "\\") {   # \${...}: not a reference here
        out = out substr (s, 1, pos + 1); s = substr (s, pos + 2); continue
      }
      out = out substr (s, 1, pos - 1)
      s = substr (s, pos + 2)
      pos = index (s, "}")
      if (pos == 0) break
      name = substr (s, 1, pos - 1)
      s = substr (s, pos + 1)
      if (name in value)
        out = out value[name]
      else if ((name in global) || name ~ /^(CMAKE_|PROJECT_|ARG)/)
        out = out "${" name "}"
      else if (! (name in unset)) {
        unset[name] = num
        unsets = unsets (unsets == "" ? "" : ", ") "${" name "} (line " num ")"
      }
    }
    return out s
  }
  # One add_custom_command() or add_custom_target() of the function.
  function block (text, first,   n, i, t, tok, state, k) {
    n = split (text, tok, /[ \t\n()]+/)
    nb ++
    line[nb] = first
    kind[nb] = (text ~ /add_custom_target/) ? "target" : "command"
    state = (kind[nb] == "target") ? "NAME" : ""
    for (i = 1; i <= n; i ++) {
      t = tok[i]
      if (t == "" || t == "add_custom_command" || t == "add_custom_target") continue
      if (keyword (t)) { state = t; continue }
      gsub (/"/, "", t)
      if (state == "NAME")    { tname[nb] = t; state = "" }
      if (state == "OUTPUT")  out[nb] = out[nb] " " t
      if (state == "COMMAND") cmd[nb] = cmd[nb] " " t
      if (state == "DEPENDS" || state == "MAIN_DEPENDENCY") dep[nb] = dep[nb] " " t
    }
  }
  # True when the list s (words) holds the file f, written in full or
  # relative to the directory ${dir}.
  function holds (s, f, dir,   n, i, w, short) {
    short = f
    sub ("^\\$\\{" dir "\\}/", "", short)
    n = split (s, w, " ")
    for (i = 1; i <= n; i ++)
      if (w[i] == f || w[i] == short) return 1
    return 0
  }
  BEGIN {
    while ((getline name < "globals.txt") > 0) global[name] = 1
    value["src"] = arg; value["ARGV0"] = arg
  }
  /^[ \t]*function[ \t]*\([ \t]*suffix_fortran_file[ \t)]/ { inside = 1; found = 1; next }
  inside && /^[ \t]*endfunction[ \t]*\(/ { inside = 0 }
  ! inside { next }
  /^[ \t]*#/ { next }
  {
    text = expand ($0, NR)
    if (text ~ /^[ \t]*get_filename_component[ \t]*\(/) {
      n = split (text, w, /[ \t()]+/)                      # "", get_filename_component, var, file, mode
      v = w[4]; sub (/^.*\//, "", v)
      if (w[5] == "NAME_WLE")     sub (/\.[^.]*$/, "", v)
      else if (w[5] == "NAME_WE") sub (/\..*$/, "", v)
      value[w[3]] = v
    }
    else if (text ~ /^[ \t]*set[ \t]*\([ \t]*[A-Za-z_][A-Za-z0-9_]*[ \t]+[^ \t)]+\)[ \t]*$/) {
      n = split (text, w, /[ \t()]+/)
      gsub (/"/, "", w[4]); value[w[3]] = w[4]
    }
    if (! on && text ~ /^[ \t]*add_custom_(command|target)[ \t]*\(/) { on = 1; acc = ""; first = NR }
    if (on) {
      acc = acc "\n" text
      if (text ~ /\)[ \t]*$/) { on = 0; block (acc, first) }
    }
  }
  END {
    if (! found || nb == 0) { print "check.sh: " rel ": no function suffix_fortran_file() with custom commands" > "/dev/stderr"; exit 77 }
    status = 0
    for (b = 1; b <= nb; b ++) {
      if (kind[b] != "command") continue
      o = out[b]; sub (/^ /, "", o); sub (/^\$\{CMAKE_CURRENT_BINARY_DIR\}\//, "", o)
      if (mode == "template") {
        n = split (cmd[b], w, " ")
        for (i = 1; i <= n; i ++) {
          if (w[i] !~ /^\$\{CMAKE_CURRENT_SOURCE_DIR\}\//) continue
          if (holds (dep[b], w[i], "CMAKE_CURRENT_SOURCE_DIR")) continue
          f = w[i]; sub (/^\$\{CMAKE_CURRENT_SOURCE_DIR\}\//, "", f)
          print rel ":" line[b] ": the command that makes " o " reads " f ", which is not among its DEPENDS (" substr (dep[b], 2) ")" (unsets == "" ? "" : "; set nowhere, hence empty: " unsets)
          status = 1
        }
      }
      else {
        n = split (dep[b], w, " ")
        for (i = 1; i <= n; i ++)
          for (t = 1; t <= nb; t ++) {
            if (kind[t] != "target" || tname[t] != w[i]) continue
            m = split (dep[t], x, " ")                     # What the custom target stands for
            for (j = 1; j <= m; j ++) {
              if (holds (dep[b], x[j], "CMAKE_CURRENT_BINARY_DIR")) continue
              f = x[j]; sub (/^\$\{CMAKE_CURRENT_BINARY_DIR\}\//, "", f)
              print rel ":" line[b] ": the command that makes " o " depends on " w[i] ", a custom target (line " line[t] "), and not on the file " f " that it stands for: the command is not run again when " f " changes"
              status = 1
            }
          }
      }
    }
    exit status
  }' "$tree/$rel"
