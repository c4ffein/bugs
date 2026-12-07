# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A project that only looks for an installed Scotch.

cmake_minimum_required(VERSION 3.10)

project(consumer LANGUAGES C)

find_package(SCOTCH CONFIG REQUIRED)

message(STATUS "SCOTCH found in ${SCOTCH_DIR}")
