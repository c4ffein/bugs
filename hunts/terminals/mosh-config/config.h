/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* Stands in for the config.h mosh's configure script generates: the
** emulator sources we compile (src/terminal/, minus the curses-based
** display init) only ask which shared_ptr the toolchain has. */

#ifndef HEGEL_IRL_MOSH_CONFIG_H
#define HEGEL_IRL_MOSH_CONFIG_H

#define HAVE_MEMORY 1
#define HAVE_STD_SHARED_PTR 1

#endif
