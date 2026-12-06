/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared generators for the test_common_* tests (usbip_common.c,
** usbip_event.c).  Include after the kernel .c files.  URBs and buffers
** are calloc'd at their exact size (not hegel_alloc'd) so ASan sees any
** access past iso_frame_desc[] or the transfer buffer; free_urb releases
** them. */
#ifndef USBIP_COMMON_GEN_H
#define USBIP_COMMON_GEN_H

static struct usb_bus gen_bus = { 1, "usbip-test-bus" };
static struct usb_device gen_udev = { .devnum = 2, .devpath = "1", .bus = &gen_bus };

static unsigned int make_pipe (int type, int ep, int devnum, int in)
{
  return ((unsigned int)type << 30) | ((unsigned int)(ep & 0xf) << 15)
       | ((unsigned int)(devnum & 0x7f) << 8) | (in ? USB_DIR_IN : 0);
}

/* An URB with room for exactly n_alloc iso descriptors and a transfer
** buffer of exactly tbl bytes (none when tbl == 0). */
static struct urb *alloc_urb (int n_alloc, u32 tbl)
{
  struct urb *u = calloc (1, sizeof *u + (size_t)n_alloc * sizeof (struct usb_iso_packet_descriptor));
  u->dev = &gen_udev;
  u->transfer_buffer_length = tbl;
  u->transfer_buffer = tbl ? calloc (1, tbl) : NULL;
  u->number_of_packets = n_alloc;
  return u;
}
static void free_urb (struct urb *u)
{
  if (!u) return;
  free (u->transfer_buffer);
  free (u);
}

static struct usbip_device *alloc_ud (enum usbip_side side)
{
  struct usbip_device *ud = calloc (1, sizeof *ud);
  ud->side = side;
  ud->tcp_socket = &kshim_socket;
  usbip_start_eh (ud);
  return ud;
}

static enum usbip_side draw_side (hegel_testcase *tc)
{
  return (enum usbip_side)hegel_draw_int (tc, USBIP_VHCI, USBIP_VUDC);
}

/* Big-endian u32 store. */
static void put_be32 (u8 *p, u32 v)
{
  p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}
static u32 get_be32 (const u8 *p)
{
  return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

/* Wire chunking for the fake socket: up to 6 drawn chunk sizes (cycled),
** or none (each recvmsg gets all it asks for). */
static int gen_chunks[6];
static void draw_chunking (hegel_testcase *tc)
{
  if (HEGEL_DRAW_BOOL ()) {
    int n = hegel_draw_int (tc, 1, 6);
    for (int i = 0; i < n; i++)
      gen_chunks[i] = hegel_draw_int (tc, 1, 64);
    kshim_wire.chunks = gen_chunks;
    kshim_wire.nchunks = n;
  }
}

/* Empty usbip_event.c's static event list (frees its entries), so no
** device pointer outlives the test and LeakSanitizer stays quiet. */
static int drain_events (void)
{
  int n = 0;
  while (get_event () != NULL)
    n++;
  return n;
}

/* The bits event_handler acts on. */
#define EH_ACT_MASK (USBIP_EH_SHUTDOWN | USBIP_EH_RESET | USBIP_EH_UNUSABLE)

#endif /* USBIP_COMMON_GEN_H */
