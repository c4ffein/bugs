#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# Usage: check.sh <tree> <case>
#
# Runs a case of ../_common/file_tasks_fork.sh, which builds the file
# handling routines of the tree so that child processes (de)compress.

exec sh "$(dirname "$0")/../_common/file_tasks_fork.sh" "$@"
