/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for saa7164-api.c + saa7164-cards.c, compiled from the kernel
** checkout.  saa7164_cmd_send (saa7164-cmd.c) is replaced by a stand-in with
** the real one's buffer contract: it rejects size == 0 or buf == NULL, sends
** the command's `size` bytes from buf (they are read here, so ASan sees a
** short buffer) and then lets the simulated firmware write a `size`-byte
** response into buf.  The firmware is a per-test callback. */
#ifndef API_HARNESS_H
#define API_HARNESS_H

#include "saa_shim.h"
#include "saa7164-api.c"
/* saa7164-cards.c (board tables, i2caddr_to_unitid/reglen) is linked as its
** own object: saa7164.h has no include guard, so one driver .c per unit. */

unsigned int saa_debug = 0xffffffffu;

const char * __asan_default_options (void) { return "detect_leaks=0"; }

void saa_shim_mdelay_hook (void) { }

/* returns SAA_OK or an error; may write up to size bytes to buf */
typedef int (*fw_fn) (u8 id, int command, u16 sel, u16 size, u8 * buf);
static fw_fn api_fw;
static int api_calls;
static volatile u8 api_sink;

int saa7164_cmd_send (struct saa7164_dev * dev, u8 id, enum tmComResCmd command,
                      u16 controlselector, u16 size, void * buf)
{
  (void) dev;
  if (size == 0 || buf == NULL)
    return SAA_ERR_BAD_PARAMETER;
  api_calls++;
  const u8 * b = buf;
  u8 acc = 0;
  for (u32 i = 0; i < size; i++)    /* the command carries size bytes of buf */
    acc ^= b[i];
  api_sink = acc;
  return api_fw ? api_fw (id, (int) command, controlselector, size, buf) : SAA_OK;
}

static struct saa7164_dev * api_make (u32 board)
{
  struct saa7164_dev * dev = calloc (1, sizeof (*dev));
  snprintf (dev->name, sizeof dev->name, "saa7164[0]");
  dev->board = board;
  for (int i = 0; i < 3; i++) {
    dev->i2c_bus[i].dev = dev;
    dev->i2c_bus[i].nr = (enum saa7164_i2c_bus_nr) i;
  }
  for (int i = 0; i < SAA7164_MAX_PORTS; i++) {
    dev->ports[i].dev = dev;
    dev->ports[i].nr = i;
  }
  api_calls = 0;
  return dev;
}

#endif /* API_HARNESS_H */
