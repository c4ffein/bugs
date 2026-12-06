/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared harness for drivers/net/ethernet/qualcomm/qca_7k_common.c (the
** QCA7000 serial / SPI framing: qcafrm_create_header / _footer and the
** byte-at-a-time receive state machine qcafrm_fsm_decode).  The kernel .c
** is #included; its own "qca_7k_common.h" comes from the checkout.
**
** Also here: an encoder for well-formed streams, and an independent
** reference decoder written from the frame format the header documents
** (SPI: 4-byte hardware length whose first two bytes must be 0; then
** AA AA AA AA, 16-bit little-endian length, 2 reserved bytes, the
** Ethernet frame, 55 55).  It keeps its phase and the remaining byte
** count in separate fields, so a long frame cannot be mistaken for a
** header state.  On a bad byte it reports the same error codes and
** restarts from the initial state, consuming the byte, like the kernel. */
#ifndef QCA_HARNESS_H
#define QCA_HARNESS_H

#include "hegel_c.h"

#include <stdlib.h>
#include <string.h>

#include "drivers/net/ethernet/qualcomm/qca_7k_common.c"

/* ---- encoder ---- */

/* Append one framed Ethernet frame of len bytes (payload) at out; spi adds
** the 4-byte hardware length prefix.  Returns bytes written. */
static size_t h_encode (u8 * out, const u8 * payload, u16 len, bool spi)
{
  size_t n = 0;
  if (spi) {
    u32 hw = (u32) len + QCAFRM_HEADER_LEN + QCAFRM_FOOTER_LEN;
    out[n++] = 0;
    out[n++] = 0;
    out[n++] = (u8) (hw >> 8);
    out[n++] = (u8) hw;
  }
  n += qcafrm_create_header (out + n, len);
  memcpy (out + n, payload, len);
  n += len;
  n += qcafrm_create_footer (out + n);
  return n;
}

/* ---- reference decoder ---- */

enum ref_phase { R_HW0, R_HW1, R_HW2, R_HW3, R_AA1, R_AA2, R_AA3, R_AA4,
                 R_LEN0, R_LEN1, R_RSVD1, R_RSVD2, R_DATA, R_F1, R_F2 };

struct ref_dec {
  enum ref_phase phase, init;
  u32 len, off;
};

static void ref_init (struct ref_dec * d, bool spi)
{
  d->init = spi ? R_HW0 : R_AA1;
  d->phase = d->init;
  d->len = d->off = 0;
}

static s32 ref_decode (struct ref_dec * d, u8 * buf, u32 buf_len, u8 b)
{
  switch (d->phase) {
  case R_HW0: case R_HW1:
    d->phase = b ? d->init : d->phase + 1;
    return QCAFRM_GATHER;
  case R_HW2: case R_HW3:
    d->phase++;
    return QCAFRM_GATHER;
  case R_AA1: case R_AA2: case R_AA3: case R_AA4:
    if (b != 0xAA) { d->phase = d->init; return QCAFRM_NOHEAD; }
    d->phase++;
    return QCAFRM_GATHER;
  case R_LEN0:
    d->len = b;
    d->phase = R_LEN1;
    return QCAFRM_GATHER;
  case R_LEN1:
    d->len |= (u32) b << 8;
    d->phase = R_RSVD1;
    return QCAFRM_GATHER;
  case R_RSVD1:
    d->phase = R_RSVD2;
    return QCAFRM_GATHER;
  case R_RSVD2:
    if (d->len > buf_len || d->len < QCAFRM_MIN_LEN) { d->phase = d->init; return QCAFRM_INVLEN; }
    d->off = 0;
    d->phase = R_DATA;
    return QCAFRM_GATHER;
  case R_DATA:
    buf[d->off++] = b;
    if (d->off == d->len) d->phase = R_F1;
    return QCAFRM_GATHER;
  case R_F1:
    if (b != 0x55) { d->phase = d->init; return QCAFRM_NOTAIL; }
    d->phase = R_F2;
    return QCAFRM_GATHER;
  case R_F2:
    d->phase = d->init;
    if (b != 0x55) return QCAFRM_NOTAIL;
    return (s32) d->len;
  }
  return QCAFRM_GATHER;
}

static const char * h_ret_name (s32 r)
{
  switch (r) {
  case QCAFRM_GATHER:   return "GATHER";
  case QCAFRM_NOHEAD:   return "NOHEAD";
  case QCAFRM_NOTAIL:   return "NOTAIL";
  case QCAFRM_INVLEN:   return "INVLEN";
  case QCAFRM_INVFRAME: return "INVFRAME";
  default:              return r > 0 ? "frame" : "?";
  }
}

#endif /* QCA_HARNESS_H */
