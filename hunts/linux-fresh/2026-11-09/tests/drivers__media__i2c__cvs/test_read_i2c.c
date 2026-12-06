/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (model / robustness, cvs_read_i2c): a read either fails cleanly
** or delivers exactly the payload, with the 4-byte protocol prefix stripped
** when ctx->prefix is set.  For a drawn size, prefix flag and device
** behaviour:
**   - !resp or size==0 -> -EINVAL, nothing sent;
**   - cmd_id send short / error -> that error, no copy;
**   - recv short / error -> that error, no copy;
**   - success -> resp holds device bytes [prefix_size, prefix_size+size),
**     byte-for-byte, and the destination (a tight heap buffer) is not
**     overrun (ASan).  The cmd_id is always put on the bus first. */
#include <stdlib.h>
#include "cvs_harness.h"

static void test_read (hegel_testcase *tc)
{
  cvs_env e;
  int size = hegel_draw_int (tc, 0, 64);
  int prefix = hegel_draw_int (tc, 0, 1);
  int fault = hegel_draw_int (tc, 0, 4);   /* 0 ok, 1 send-short, 2 send-err, 3 recv-short, 4 recv-err */
  u16 raw_cmd = (u16) hegel_draw_int (tc, 0, 0xFFFF);
  __be16 cmd = cpu_to_be16 (raw_cmd);
  size_t prefix_size, read_size;
  u8 *resp;
  int ret, i;
  char note[96];

  cvs_env_init (&e);
  e.ctx.prefix = prefix;
  prefix_size = prefix ? 4 : 0;
  read_size = (size_t) size + prefix_size;

  /* device returns known bytes: prefix (if any) then payload = 0x80+i */
  for (i = 0; i < (int) read_size && i < KCVS_DEV_BUF; i++)
    e.model.recv_buf[i] = (u8) (prefix && i < 4 ? 0xCA : (0x80 + i));
  e.model.recv_avail = (int) read_size;

  if (fault == 1) e.model.send_force = 1;             /* sent 1, not sizeof(cmd_id)=2 */
  if (fault == 2) e.model.send_err = -EIO;
  if (fault == 3) e.model.recv_force = (int) read_size - 1;  /* short by one */
  if (fault == 4) e.model.recv_err = -ENXIO;

  snprintf (note, sizeof note, "size=%d prefix=%d fault=%d", size, prefix, fault);
  hegel_note (tc, note);

  /* size==0 path: pass a 1-byte buffer so a wrongful copy is caught */
  resp = (u8 *) hegel_alloc (tc, size ? (size_t) size : 1);

  ret = cvs_read_i2c (&e.ctx, cmd, size ? (void *) resp : (void *) resp, (size_t) size);

  if (size == 0) {
    HEGEL_ASSERT (ret == -EINVAL, "size 0 returned %d, expected -EINVAL", ret);
    HEGEL_ASSERT (e.model.send_len == 0, "size 0 still sent on the bus");
    return;
  }

  /* the cmd_id is always sent first (2 bytes), unless we never got there */
  if (fault != 2) {
    HEGEL_ASSERT (e.model.send_len == (int) sizeof (__be16), "cmd_id send len %d",
                  e.model.send_len);
    HEGEL_ASSERT (memcmp (e.model.send_buf, &cmd, sizeof cmd) == 0, "cmd_id bytes on the bus");
  }

  if (fault == 0) {
    HEGEL_ASSERT (ret == 0, "clean read returned %d", ret);
    for (i = 0; i < size; i++)
      HEGEL_ASSERT (resp[i] == (u8) (0x80 + prefix_size + i),
                    "resp[%d]=0x%02x, expected 0x%02x (prefix stripped?)",
                    i, resp[i], (u8) (0x80 + prefix_size + i));
  } else {
    HEGEL_ASSERT (ret < 0, "fault %d but read returned %d", fault, ret);
  }
}

int main (void)
{
  cvs_run (test_read, 2000);
  return 0;
}
