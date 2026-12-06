/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Harness for tests that compile drivers/media/platform/samsung/s5p-mfc/
** s5p_mfc_opr_v6.c straight from the kernel checkout (it is #included below,
** so its static functions are reachable).  Provides:
**   - a fake MMIO register window (dev->regs_base) whose accesses are checked
**     by kshim_reg_ok: an access outside it (e.g. through a register pointer
**     s5p_mfc_init_regs_v6_plus left NULL for this MFC version) is dropped and
**     recorded, so tests can assert "every register access lands in the
**     window" instead of segfaulting;
**   - the five MFC v6+ variants as s5p_mfc.c declares them (sizes from the
**     regs-mfc-*.h macros);
**   - stubs for the few external functions opr_v6.c calls. */
#ifndef MFC_V6_HARNESS_H
#define MFC_V6_HARNESS_H

#include "kshim.h"
#include "s5p_mfc_opr_v6.c"

/* ---------------- register window ---------------- */

#define H_REG_WIN 0x11000u   /* highest v6..v12 offset is < 0x10000 */

static uint8_t * h_regs;
static int h_oob_count;
static int h_oob_write;
static uintptr_t h_oob_addr;

int kshim_reg_ok (const volatile void * addr, int is_write)
{
  uintptr_t a = (uintptr_t) addr, b = (uintptr_t) h_regs;
  if (h_regs != NULL && a >= b && a + 4 <= b + H_REG_WIN && (a - b) % 4 == 0)
    return 1;
  if (h_oob_count++ == 0) {
    h_oob_write = is_write;
    h_oob_addr = a;
  }
  return 0;
}

static u32 h_rd (void * reg)
{
  return reg ? readl (reg) : 0xDEADBEEFu;
}

/* ---------------- variants ---------------- */

enum { HV_V6, HV_V7, HV_V8, HV_V10, HV_V12, HV_N };

static const char * const h_vname[HV_N] = { "v6", "v7", "v8", "v10", "v12" };

static const struct s5p_mfc_buf_size_v6 h_bs6[HV_N] = {
  [HV_V6] = { .dev_ctx = MFC_CTX_BUF_SIZE_V6, .h264_dec_ctx = MFC_H264_DEC_CTX_BUF_SIZE_V6,
              .other_dec_ctx = MFC_OTHER_DEC_CTX_BUF_SIZE_V6,
              .h264_enc_ctx = MFC_H264_ENC_CTX_BUF_SIZE_V6,
              .other_enc_ctx = MFC_OTHER_ENC_CTX_BUF_SIZE_V6 },
  [HV_V7] = { .dev_ctx = MFC_CTX_BUF_SIZE_V7, .h264_dec_ctx = MFC_H264_DEC_CTX_BUF_SIZE_V7,
              .other_dec_ctx = MFC_OTHER_DEC_CTX_BUF_SIZE_V7,
              .h264_enc_ctx = MFC_H264_ENC_CTX_BUF_SIZE_V7,
              .other_enc_ctx = MFC_OTHER_ENC_CTX_BUF_SIZE_V7 },
  [HV_V8] = { .dev_ctx = MFC_CTX_BUF_SIZE_V8, .h264_dec_ctx = MFC_H264_DEC_CTX_BUF_SIZE_V8,
              .other_dec_ctx = MFC_OTHER_DEC_CTX_BUF_SIZE_V8,
              .h264_enc_ctx = MFC_H264_ENC_CTX_BUF_SIZE_V8,
              .other_enc_ctx = MFC_OTHER_ENC_CTX_BUF_SIZE_V8 },
  [HV_V10] = { .dev_ctx = MFC_CTX_BUF_SIZE_V10, .h264_dec_ctx = MFC_H264_DEC_CTX_BUF_SIZE_V10,
               .other_dec_ctx = MFC_OTHER_DEC_CTX_BUF_SIZE_V10,
               .h264_enc_ctx = MFC_H264_ENC_CTX_BUF_SIZE_V10,
               .hevc_enc_ctx = MFC_HEVC_ENC_CTX_BUF_SIZE_V10,
               .other_enc_ctx = MFC_OTHER_ENC_CTX_BUF_SIZE_V10 },
  [HV_V12] = { .dev_ctx = MFC_CTX_BUF_SIZE_V12, .h264_dec_ctx = MFC_H264_DEC_CTX_BUF_SIZE_V12,
               .other_dec_ctx = MFC_OTHER_DEC_CTX_BUF_SIZE_V12,
               .h264_enc_ctx = MFC_H264_ENC_CTX_BUF_SIZE_V12,
               .hevc_enc_ctx = MFC_HEVC_ENC_CTX_BUF_SIZE_V12,
               .other_enc_ctx = MFC_OTHER_ENC_CTX_BUF_SIZE_V12 },
};

static const struct s5p_mfc_buf_size h_bs[HV_N] = {
  [HV_V6]  = { .fw = MAX_FW_SIZE_V6,  .cpb = MAX_CPB_SIZE_V6,  .priv = &h_bs6[HV_V6] },
  [HV_V7]  = { .fw = MAX_FW_SIZE_V7,  .cpb = MAX_CPB_SIZE_V7,  .priv = &h_bs6[HV_V7] },
  [HV_V8]  = { .fw = MAX_FW_SIZE_V8,  .cpb = MAX_CPB_SIZE_V8,  .priv = &h_bs6[HV_V8] },
  [HV_V10] = { .fw = MAX_FW_SIZE_V10, .cpb = MAX_CPB_SIZE_V10, .priv = &h_bs6[HV_V10] },
  [HV_V12] = { .fw = MAX_FW_SIZE_V12, .cpb = MAX_CPB_SIZE_V12, .priv = &h_bs6[HV_V12] },
};

static const struct s5p_mfc_variant h_var[HV_N] = {
  [HV_V6]  = { .version = MFC_VERSION_V6,  .version_bit = MFC_V6_BIT,  .port_num = 1,
               .buf_size = &h_bs[HV_V6] },
  [HV_V7]  = { .version = MFC_VERSION_V7,  .version_bit = MFC_V7_BIT,  .port_num = 1,
               .buf_size = &h_bs[HV_V7] },
  [HV_V8]  = { .version = MFC_VERSION_V8,  .version_bit = MFC_V8_BIT,  .port_num = 1,
               .buf_size = &h_bs[HV_V8] },
  [HV_V10] = { .version = MFC_VERSION_V10, .version_bit = MFC_V10_BIT, .port_num = 1,
               .buf_size = &h_bs[HV_V10] },
  [HV_V12] = { .version = MFC_VERSION_V12, .version_bit = MFC_V12_BIT, .port_num = 1,
               .buf_size = &h_bs[HV_V12] },
};

/* ---------------- hw command stub ---------------- */

static int h_cmd_count;
static int h_last_cmd;

static int h_cmd_host2risc (struct s5p_mfc_dev * dev, int cmd,
                            const struct s5p_mfc_cmd_args * args)
{
  (void) dev; (void) args;
  h_cmd_count++;
  h_last_cmd = cmd;
  return 0;
}
static int h_cmd_dev (struct s5p_mfc_dev * dev) { (void) dev; return 0; }
static int h_cmd_ctx (struct s5p_mfc_ctx * ctx) { (void) ctx; return 0; }

static const struct s5p_mfc_hw_cmds h_cmds = {
  .cmd_host2risc = h_cmd_host2risc,
  .sys_init_cmd = h_cmd_dev,
  .sleep_cmd = h_cmd_dev,
  .wakeup_cmd = h_cmd_dev,
  .open_inst_cmd = h_cmd_ctx,
  .close_inst_cmd = h_cmd_ctx,
};

/* ---------------- external functions opr_v6.c calls ---------------- */

int mfc_debug_level = 0;

/* Coherent-DMA model for s5p_mfc_alloc_generic_buf: DMA-API.rst guarantees
** the address is aligned to the smallest PAGE_SIZE order >= size. */
static u32 h_next_dma = 0x40000000u;
static int h_alloc_fail;      /* when set, generic/priv allocations fail */

static u32 h_order_align (size_t size)
{
  u32 a = PAGE_SIZE;
  while (a < size && a < 0x10000000u)
    a <<= 1;
  return a;
}

int s5p_mfc_alloc_generic_buf (struct s5p_mfc_dev * dev, unsigned int mem_ctx,
                               struct s5p_mfc_priv_buf * b)
{
  (void) dev;
  if (h_alloc_fail)
    return -ENOMEM;
  u32 a = h_order_align (b->size);
  h_next_dma = ALIGN (h_next_dma, a);
  b->ctx = mem_ctx;
  b->dma = h_next_dma;
  b->virt = (void *) (uintptr_t) 0x1;   /* never dereferenced by opr_v6 */
  h_next_dma += ALIGN ((u32) b->size, a);
  return 0;
}

void s5p_mfc_release_generic_buf (struct s5p_mfc_dev * dev, struct s5p_mfc_priv_buf * b)
{
  (void) dev;
  b->virt = NULL;
  b->dma = 0;
  b->size = 0;
}

int s5p_mfc_alloc_priv_buf (struct s5p_mfc_dev * dev, unsigned int mem_ctx,
                            struct s5p_mfc_priv_buf * b)
{
  (void) dev;
  if (h_alloc_fail)
    return -ENOMEM;
  b->ctx = mem_ctx;
  b->virt = calloc (1, b->size ? b->size : 1);
  if (!b->virt)
    return -ENOMEM;
  b->dma = ALIGN (h_next_dma, SZ_64K);
  h_next_dma = b->dma + ALIGN ((u32) b->size, SZ_64K);
  return 0;
}

void s5p_mfc_release_priv_buf (struct s5p_mfc_dev * dev, struct s5p_mfc_priv_buf * b)
{
  (void) dev;
  free (b->virt);
  b->virt = NULL;
  b->dma = 0;
  b->size = 0;
}

int s5p_mfc_clock_on (struct s5p_mfc_dev * dev) { (void) dev; return 0; }
void s5p_mfc_clock_off (struct s5p_mfc_dev * dev) { (void) dev; }
void s5p_mfc_clean_ctx_int_flags (struct s5p_mfc_ctx * ctx) { (void) ctx; }
int s5p_mfc_get_new_ctx (struct s5p_mfc_dev * dev) { (void) dev; return -1; }

/* ---------------- environment ---------------- */

struct h_env {
  struct s5p_mfc_dev * dev;
  struct s5p_mfc_ctx * ctx;
  struct s5p_mfc_fmt src_fmt;
  struct s5p_mfc_fmt dst_fmt;
  int vidx;
};

/* Build a device + context for variant vidx.  Memory is case-owned. */
static void h_setup (hegel_testcase * tc, struct h_env * e, int vidx, int fw_v2)
{
  e->vidx = vidx;
  h_regs = hegel_alloc (tc, H_REG_WIN);
  h_oob_count = 0;
  h_oob_write = 0;
  h_oob_addr = 0;
  h_cmd_count = 0;
  h_last_cmd = -1;
  h_next_dma = 0x40000000u;
  h_alloc_fail = 0;

  e->dev = hegel_alloc (tc, sizeof (*e->dev));
  e->ctx = hegel_alloc (tc, sizeof (*e->ctx));
  e->dev->regs_base = h_regs;
  e->dev->variant = &h_var[vidx];
  e->dev->fw_ver = fw_v2 ? MFC_FW_V2 : MFC_FW_V1;
  e->dev->mfc_regs = s5p_mfc_init_regs_v6_plus (e->dev);
  e->dev->mfc_ops = s5p_mfc_init_hw_ops_v6 ();
  e->dev->mfc_cmds = &h_cmds;

  e->ctx->dev = e->dev;
  e->ctx->src_fmt = &e->src_fmt;
  e->ctx->dst_fmt = &e->dst_fmt;
  INIT_LIST_HEAD (&e->ctx->src_queue);
  INIT_LIST_HEAD (&e->ctx->dst_queue);
  INIT_LIST_HEAD (&e->ctx->ref_queue);
  e->dev->ctx[0] = e->ctx;
}

/* ---------------- format tables (from s5p_mfc_enc.c / s5p_mfc_dec.c) ---------------- */

/* Raw formats each MFC version accepts, as the .versions bits in the
** encoder's and decoder's formats[] say. */
static u32 h_raw_fmt (hegel_testcase * tc, int vidx)
{
  switch (vidx) {
  case HV_V6: case HV_V7: {
    static const u32 f[] = { V4L2_PIX_FMT_NV12M, V4L2_PIX_FMT_NV21M, V4L2_PIX_FMT_NV12MT_16X16 };
    return f[hegel_draw_int (tc, 0, 2)];
  }
  case HV_V8: case HV_V10: {
    static const u32 f[] = { V4L2_PIX_FMT_NV12M, V4L2_PIX_FMT_NV21M };
    return f[hegel_draw_int (tc, 0, 1)];
  }
  default: {
    static const u32 f[] = { V4L2_PIX_FMT_NV12M, V4L2_PIX_FMT_NV21M,
                             V4L2_PIX_FMT_YUV420M, V4L2_PIX_FMT_YVU420M };
    return f[hegel_draw_int (tc, 0, 3)];
  }
  }
}

static int h_is_3plane (u32 fourcc)
{
  return fourcc == V4L2_PIX_FMT_YUV420M || fourcc == V4L2_PIX_FMT_YVU420M;
}

static const char * h_fmt_name (u32 f)
{
  switch (f) {
  case V4L2_PIX_FMT_NV12M: return "NV12M";
  case V4L2_PIX_FMT_NV21M: return "NV21M";
  case V4L2_PIX_FMT_NV12MT_16X16: return "NV12MT_16X16";
  case V4L2_PIX_FMT_YUV420M: return "YUV420M";
  case V4L2_PIX_FMT_YVU420M: return "YVU420M";
  default: return "?";
  }
}

/* Encoder codecs each version supports (s5p_mfc_enc.c formats[]). */
static int h_enc_codec (hegel_testcase * tc, int vidx)
{
  static const int c[] = { S5P_MFC_CODEC_H264_ENC, S5P_MFC_CODEC_MPEG4_ENC,
                           S5P_MFC_CODEC_H263_ENC, S5P_MFC_CODEC_VP8_ENC,
                           S5P_MFC_CODEC_HEVC_ENC };
  int n = vidx >= HV_V10 ? 5 : vidx >= HV_V7 ? 4 : 3;
  return c[hegel_draw_int (tc, 0, n - 1)];
}

/* Decoder codecs each version supports (s5p_mfc_dec.c formats[]). */
static int h_dec_codec (hegel_testcase * tc, int vidx)
{
  static const int c[] = { S5P_MFC_CODEC_H264_DEC, S5P_MFC_CODEC_H264_MVC_DEC,
                           S5P_MFC_CODEC_MPEG4_DEC, S5P_MFC_CODEC_MPEG2_DEC,
                           S5P_MFC_CODEC_H263_DEC, S5P_MFC_CODEC_VC1_DEC,
                           S5P_MFC_CODEC_VC1RCV_DEC, S5P_MFC_CODEC_VP8_DEC,
                           S5P_MFC_CODEC_HEVC_DEC, S5P_MFC_CODEC_VP9_DEC };
  int n = vidx >= HV_V10 ? 10 : 8;
  return c[hegel_draw_int (tc, 0, n - 1)];
}

/* Region bookkeeping for buffer-layout properties. */
struct h_region { u64 start, size; const char * what; int idx; };

#endif /* MFC_V6_HARNESS_H */
