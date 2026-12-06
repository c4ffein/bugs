/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The few USB chapter-9 constants the driver uses (values per the USB spec). */
#ifndef USBHS_SHIM_CH9_H
#define USBHS_SHIM_CH9_H
#include <kshim.h>

#define USB_ENDPOINT_XFERTYPE_MASK 0x03
#define USB_ENDPOINT_XFER_CONTROL  0
#define USB_ENDPOINT_XFER_ISOC     1
#define USB_ENDPOINT_XFER_BULK     2
#define USB_ENDPOINT_XFER_INT      3

struct usb_ctrlrequest {
  u8  bRequestType;
  u8  bRequest;
  u16 wValue;
  u16 wIndex;
  u16 wLength;
} __attribute__((packed));

#endif
