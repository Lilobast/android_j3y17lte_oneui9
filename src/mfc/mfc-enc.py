#!/usr/bin/env python3
"""J3 One UI 9: s5p-mfc encoder on the Exynos 7570 firmware runner (after mfc-hrvc.py). Usage: mfc-enc.py <kernel tree>. Can run twice.
Mainline allocates the codec buffer at REQBUFS and adds the scratch size it learns from the header afterwards: the hardware
would then write behind the buffer (no IOMMU here) and the free would return more than was allocated. Stock allocates after
the header; try_run holds a spinlock here, so: room is reserved in advance and checked before INIT_BUFS is sent."""
import sys
K = sys.argv[1].rstrip("/")
if not K.endswith("oneui9/kernel/all"): sys.exit("only for ~/oneui9/kernel/all")
D = K + "/drivers/media/platform/s5p-mfc/"
def edit(name, pairs):
    s = open(D + name).read(); n = 0
    for old, new in pairs:
        if new in s: continue
        if s.count(old) != 1: sys.exit("%s: %d matches for %r" % (name, s.count(old), old[:70]))
        s = s.replace(old, new); n += 1
    open(D + name, "w").write(s); print(name, n, "changes")

edit("s5p_mfc_common.h", [("	size_t scratch_buf_size;\n", "	size_t scratch_buf_size;\n	bool enc_reserved;	/* J3: bank1 has a fixed size with room for the scratch buffer */\n")])
edit("s5p_mfc_enc.c", [
 ("			ctx->bank1.size += ctx->scratch_buf_size;\n",
  "			if (!ctx->enc_reserved)\n				ctx->bank1.size += ctx->scratch_buf_size;\n"),
])
edit("s5p_mfc_opr_v6.c", [
 # stock gives this version a TMV buffer too; with size 0 the address would point behind the allocation
 ("		if (IS_MFCV10(dev)) {\n			ctx->tmv_buffer_size = 0;\n		} else if (IS_MFCV8_PLUS(dev))\n",
  "		if (IS_MFCV10(dev) && !dev->hrvc) {\n			ctx->tmv_buffer_size = 0;\n		} else if (IS_MFCV8_PLUS(dev))\n"),
 ("		writel(ctx->img_width, mfc_regs->e_source_first_plane_stride);\n		writel(ctx->img_width, mfc_regs->e_source_second_plane_stride);\n",
  "		unsigned int stride = dev->hrvc ? ctx->buf_width : ctx->img_width;\n\n"
  "		writel(stride, mfc_regs->e_source_first_plane_stride);\n		writel(stride, mfc_regs->e_source_second_plane_stride);\n"),
 # reserve: at least 4 reference pictures and 2 MB scratch
 ("	/* Allocate only if memory from bank 1 is necessary */\n",
  "	ctx->enc_reserved = dev->hrvc && ctx->type == MFCINST_ENCODER;\n"
  "	if (ctx->enc_reserved)\n"
  "		ctx->bank1.size = SZ_2M + ctx->tmv_buffer_size + max(ctx->pb_count, 4) *\n"
  "			(ctx->luma_dpb_size + ctx->chroma_dpb_size + ctx->me_buffer_size);\n\n"
  "	/* Allocate only if memory from bank 1 is necessary */\n"),
 ("	buf_addr1 = ctx->bank1.dma;\n	buf_size1 = ctx->bank1.size;\n\n	mfc_debug(2, \"Buf1: %p (%d)\\n\", (void *)buf_addr1, buf_size1);\n\n	if (IS_MFCV10(dev)) {\n		/* start address of per buffer is aligned */\n",
  "	buf_addr1 = ctx->bank1.dma;\n	buf_size1 = ctx->bank1.size;\n\n	mfc_debug(2, \"Buf1: %p (%d)\\n\", (void *)buf_addr1, buf_size1);\n\n"
  "	if (dev->hrvc) {\n		size_t need;\n\n"
  "		ctx->scratch_buf_size = ALIGN(ctx->scratch_buf_size, 256);\n"
  "		need = ctx->scratch_buf_size + ctx->tmv_buffer_size + ctx->pb_count *\n"
  "			(ctx->luma_dpb_size + ctx->chroma_dpb_size + ctx->me_buffer_size);\n"
  "		pr_info(\"s5p-mfc hrvc: encoder %dx%d, %d references, scratch %zu, needs %zu of %zu\\n\", ctx->img_width,\n"
  "			ctx->img_height, ctx->pb_count, ctx->scratch_buf_size, need, ctx->bank1.size);\n"
  "		if (!ctx->bank1.virt || !ctx->enc_reserved || ctx->pb_count < 1 || ctx->pb_count > 16 || need > ctx->bank1.size) {\n"
  "			mfc_err(\"hrvc: encoder buffer too small, not started\\n\");\n			return -ENOMEM;\n		}\n	}\n\n"
  "	if (IS_MFCV10(dev)) {\n		/* start address of per buffer is aligned */\n"),
 # stock's defaults for what mainline leaves alone (the shared page is only cleared at reset)
 ("	/* width */\n	writel(ctx->img_width, mfc_regs->e_frame_width); /* 16 align */\n",
  "	if (dev->hrvc) {\n		writel(0, mfc_regs->e_enc_options);\n		writel(0, mfc_regs->e_fixed_picture_qp);\n"
  "		writel(0x4000, mfc_regs->e_rc_config);\n		writel(0, mfc_regs->e_vbv_buffer_size);\n"
  "		writel(0, mfc_regs->e_vbv_init_delay);\n		writel(0x1e0001, mfc_regs->e_rc_frame_rate);\n"
  "		writel(8, mfc_regs->e_num_t_layer);\n		writel(0x3000, mfc_regs->e_h264_options);\n"
  "		writel(0x80, mfc_regs->e_mv_hor_range);\n		writel(0x80, mfc_regs->e_mv_ver_range);\n	}\n\n"
  "	/* width */\n	writel(ctx->img_width, mfc_regs->e_frame_width); /* 16 align */\n"),
 ("	/* setting for MV range [16, 256] */\n	reg = (p->mv_h_range & S5P_FIMV_E_MV_RANGE_V6_MASK);\n",
  "	if (dev->hrvc) {	/* stock */\n		p->mv_h_range = 0x80;\n		p->mv_v_range = 0x80;\n	}\n"
  "	/* setting for MV range [16, 256] */\n	reg = (p->mv_h_range & S5P_FIMV_E_MV_RANGE_V6_MASK);\n"),
])
# key frame on request and bitrate change while running, as stock does it (mainline v6+ ignores both)
edit("s5p_mfc_common.h", [("	bool enc_reserved;", "	bool enc_new_bitrate;	/* J3: tell the firmware with the next picture */\n	bool enc_reserved;")])
edit("s5p_mfc_enc.c", [("		p->rc_bitrate = ctrl->val;\n", "		ctx->enc_new_bitrate = p->rc_bitrate != ctrl->val;\n		p->rc_bitrate = ctrl->val;\n")])
edit("s5p_mfc_opr_v6.c", [
 ("	if (ctx->state != MFCINST_FINISHING)\n		cmd = S5P_FIMV_CH_FRAME_START_V6;\n",
  "	if (dev->hrvc) {\n		writel(ctx->force_frame_type & 3, mfc_regs->e_frame_insertion);\n"
  "		writel(ctx->enc_new_bitrate ? 1 << 2 : 0, mfc_regs->e_param_change);\n"
  "		if (ctx->enc_new_bitrate)\n			writel(ctx->enc_params.rc_bitrate, mfc_regs->e_rc_bit_rate);\n"
  "		ctx->force_frame_type = 0;\n		ctx->enc_new_bitrate = false;\n	}\n"
  "	if (ctx->state != MFCINST_FINISHING)\n		cmd = S5P_FIMV_CH_FRAME_START_V6;\n"),
 ("	writel(0x0, mfc_regs->e_param_change);\n", "	writel(0x0, mfc_regs->e_param_change);\n	ctx->enc_new_bitrate = false;\n"),
])
# the work bit is cleared here although pictures may already wait: without another QBUF nothing would start (seen on the phone, test 8)
edit("s5p_mfc.c", [
 ("		ctx->state = MFCINST_RUNNING;\n		if (!ctx->dpb_flush_flag && ctx->head_processed) {\n",
  "		ctx->state = MFCINST_RUNNING;\n		if (ctx->type == MFCINST_ENCODER && ctx->src_queue_cnt && ctx->dst_queue_cnt)\n			set_work_bit(ctx);\n"
  "		if (!ctx->dpb_flush_flag && ctx->head_processed) {\n"),
])
print("ok")
