/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/crc32.h>: crc32 () is the kernel's crc32_le, the
** reflected CRC-32 (polynomial 0xEDB88320) started from the caller's seed,
** with no inversion at either end.  Written from the definition of the
** checksum, one table lookup per byte: every input byte is read exactly
** once and in order, so ASan reports an over-long length at the first byte
** past the buffer.
*/
#ifndef HUNT_SHIM_LINUX_CRC32_H
#define HUNT_SHIM_LINUX_CRC32_H

#include <stddef.h>
#include <stdint.h>

static uint32_t hunt_crc32_table[256];
static int      hunt_crc32_ready;

static inline uint32_t crc32 (uint32_t crc, const void *buf, size_t len)
{
  const unsigned char *p = buf;

  if (!hunt_crc32_ready) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t v = i;
      for (int k = 0; k < 8; k++)
        v = (v & 1u) ? (v >> 1) ^ 0xEDB88320u : v >> 1;
      hunt_crc32_table[i] = v;
    }
    hunt_crc32_ready = 1;
  }
  while (len--)
    crc = hunt_crc32_table[(crc ^ *p++) & 0xffu] ^ (crc >> 8);
  return crc;
}

#endif /* HUNT_SHIM_LINUX_CRC32_H */
