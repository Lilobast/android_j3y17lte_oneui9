#!/usr/bin/env python3
"""J3 One UI 9 (from LineageOS 24 work/phase6/mfc): MFC firmware runner (HRVC) for s5p-mfc. Usage: mfc-hrvc.py <kernel tree>. Works on the own copy only; run twice = no change."""
import os, shutil, sys
K = sys.argv[1].rstrip("/"); H = os.path.dirname(os.path.abspath(__file__))
if not K.endswith("oneui9/kernel/all"): sys.exit("only for ~/oneui9/kernel/all")
D = K + "/drivers/media/platform/s5p-mfc/"
for f in ("s5p_mfc_hrvc.c", "s5p_mfc_hrvc.h"): shutil.copyfile(H + "/" + f, D + f)

def edit(name, pairs):
    p = D + name; s = open(p).read(); n = 0
    for old, new in pairs:
        if new in s: continue
        if s.count(old) != 1: sys.exit("%s: %d matches for:\n%s" % (name, s.count(old), old))
        s = s.replace(old, new); n += 1
    open(p, "w").write(s); print(name, n, "changes")

edit("Makefile", [("s5p-mfc-y += s5p_mfc.o s5p_mfc_intr.o\n", "s5p-mfc-y += s5p_mfc.o s5p_mfc_intr.o s5p_mfc_hrvc.o\n")])
edit("s5p_mfc_common.h", [
 ("	void __iomem		*regs_base;\n	int			irq;\n",
  "	void __iomem		*regs_base;\n	bool			hrvc;	/* Exynos 7570: s5p_mfc_hrvc.c, set per first open */\n	int			irq;\n"),
 ("#define mfc_read(dev, offset)		readl(dev->regs_base + (offset))\n"
  "#define mfc_write(dev, data, offset)	writel((data), dev->regs_base + \\\n								(offset))\n",
  "/* hrvc: the host interface is RAM, and the RISC's own registers do not exist */\n"
  "#define mfc_reg(dev, offset)		((dev)->hrvc ? s5p_mfc_hrvc_reg(dev, offset) : \\\n"
  "						(dev)->regs_base + (offset))\n"
  "#define mfc_read(dev, offset)		readl(mfc_reg(dev, offset))\n"
  "#define mfc_write(dev, data, offset)	writel((data), mfc_reg(dev, offset))\n"),
 ('#include "regs-mfc-v10.h"\n', '#include "regs-mfc-v10.h"\n#include <linux/irqreturn.h>\n#include "s5p_mfc_hrvc.h"\n'),
])
edit("s5p_mfc_cmd_v6.c", [
 ("	mfc_write(dev, 0x1, S5P_FIMV_HOST2RISC_INT_V6);\n",
  "	if (dev->hrvc)\n		s5p_mfc_hrvc_run_cmd(dev);\n	else\n		mfc_write(dev, 0x1, S5P_FIMV_HOST2RISC_INT_V6);\n"),
 ("	mfc_write(dev, ctx->ctx.dma, S5P_FIMV_CONTEXT_MEM_ADDR_V6);\n",
  "	mfc_write(dev, ctx->ctx.dma, S5P_FIMV_CONTEXT_MEM_ADDR_V6);\n	if (dev->hrvc)\n		s5p_mfc_hrvc_set_ctx_addr(dev, ctx->ctx.virt);\n"),
])
edit("s5p_mfc_opr_v6.c", [
 ("#define S5P_MFC_REG_ADDR(dev, reg) ((dev)->regs_base + (reg))\n", "#define S5P_MFC_REG_ADDR(dev, reg) mfc_reg(dev, reg)\n"),
 ("	writel(start_num_byte, mfc_regs->d_cpb_buffer_offset);\n",
  "	writel(start_num_byte, mfc_regs->d_cpb_buffer_offset);\n"
  "	/* both callers pass the first source buffer, or 0 for \"no more data\" */\n"
  "	if (dev->hrvc)\n		s5p_mfc_hrvc_set_stream(dev, buf_addr ? &list_first_entry(&ctx->src_queue,\n"
  "				struct s5p_mfc_buf, list)->b->vb2_buf : NULL, false);\n"),
 ("		writel(ctx->img_width,\n			mfc_regs->d_first_plane_dpb_stride_size);\n		writel(ctx->img_width,\n			mfc_regs->d_second_plane_dpb_stride_size);\n",
  "		/* as stock: a multiple of 16, which is also what G_FMT reports */\n"
  "		unsigned int stride = dev->hrvc ? ctx->buf_width : ctx->img_width;\n\n"
  "		writel(stride, mfc_regs->d_first_plane_dpb_stride_size);\n		writel(stride, mfc_regs->d_second_plane_dpb_stride_size);\n"),
 ("	if (IS_MFCV7_PLUS(dev) || IS_MFCV6_V2(dev)) {\n		writel(reg, mfc_regs->d_dec_options);\n",
  "	if (dev->hrvc)\n		reg |= s5p_mfc_hrvc_dec_options();\n\n	if (IS_MFCV7_PLUS(dev) || IS_MFCV6_V2(dev)) {\n		writel(reg, mfc_regs->d_dec_options);\n"),
 ("	s5p_mfc_set_enc_stream_buffer_v6(ctx, dst_addr, dst_size);\n\n	dev->curr_ctx = ctx->num;\n	s5p_mfc_encode_one_frame_v6(ctx);\n",
  "	s5p_mfc_set_enc_stream_buffer_v6(ctx, dst_addr, dst_size);\n	if (dev->hrvc)\n		s5p_mfc_hrvc_set_stream(dev, &dst_mb->b->vb2_buf, true);\n\n	dev->curr_ctx = ctx->num;\n	s5p_mfc_encode_one_frame_v6(ctx);\n"),
 ("	s5p_mfc_set_enc_stream_buffer_v6(ctx, dst_addr, dst_size);\n	dev->curr_ctx = ctx->num;\n	s5p_mfc_init_encode_v6(ctx);\n",
  "	s5p_mfc_set_enc_stream_buffer_v6(ctx, dst_addr, dst_size);\n	if (dev->hrvc)\n		s5p_mfc_hrvc_set_stream(dev, &dst_mb->b->vb2_buf, true);\n	dev->curr_ctx = ctx->num;\n	s5p_mfc_init_encode_v6(ctx);\n"),
])
edit("s5p_mfc_ctrl.c", [
 ("	mfc_debug_enter();\n	if (!dev->fw_buf.virt) {\n", "	mfc_debug_enter();\n	if (dev->hrvc)\n		return s5p_mfc_hrvc_init_hw(dev);\n	if (!dev->fw_buf.virt) {\n"),
 ("void s5p_mfc_deinit_hw(struct s5p_mfc_dev *dev)\n{\n", "void s5p_mfc_deinit_hw(struct s5p_mfc_dev *dev)\n{\n	if (dev->hrvc) {\n		s5p_mfc_hrvc_deinit_hw(dev);\n		return;\n	}\n"),
 ("	mfc_debug_enter();\n	s5p_mfc_clock_on();\n	s5p_mfc_clean_dev_int_flags(dev);\n	ret = s5p_mfc_hw_call(dev->mfc_cmds, sleep_cmd, dev);\n",
  "	mfc_debug_enter();\n	if (dev->hrvc)\n		return s5p_mfc_hrvc_sleep(dev);\n	s5p_mfc_clock_on();\n	s5p_mfc_clean_dev_int_flags(dev);\n	ret = s5p_mfc_hw_call(dev->mfc_cmds, sleep_cmd, dev);\n"),
 ("int s5p_mfc_wakeup(struct s5p_mfc_dev *dev)\n{\n	int ret;\n\n	mfc_debug_enter();\n",
  "int s5p_mfc_wakeup(struct s5p_mfc_dev *dev)\n{\n	int ret;\n\n	mfc_debug_enter();\n	if (dev->hrvc)\n		return s5p_mfc_hrvc_wakeup(dev);\n"),
 ("	if (dev->fw_get_done)\n		return 0;\n", "	if (dev->hrvc)\n		return 0;	/* s5p_mfc_hrvc_prepare() has it */\n	if (dev->fw_get_done)\n		return 0;\n"),
])
edit("s5p_mfc_pm.c", [
 ("	/* prepare for software clock gating */\n	clk_disable(pm->clock_gate);\n\n	return 0;\n",
  "	/* prepare for software clock gating */\n	clk_disable(pm->clock_gate);\n	if (p_dev->hrvc)\n		s5p_mfc_hrvc_powered(p_dev, true);\n\n	return 0;\n"),
 ("	int i;\n\n	/* finish software clock gating */\n",
  "	int i;\n\n	/* a firmware call or bus transfer that never ended: without power it would hang the SoC */\n"
  "	if (p_dev->hrvc && s5p_mfc_hrvc_quiesce(p_dev))\n		return 0;\n\n	/* finish software clock gating */\n"),
])
edit("s5p_mfc.c", [
 ("static void s5p_mfc_watchdog(struct timer_list *t)\n{\n	struct s5p_mfc_dev *dev = from_timer(dev, t, watchdog_timer);\n\n	if (test_bit(0, &dev->hw_lock))\n		atomic_inc(&dev->watchdog_cnt);\n",
  "static void s5p_mfc_watchdog(struct timer_list *t)\n{\n	struct s5p_mfc_dev *dev = from_timer(dev, t, watchdog_timer);\n\n	if (test_bit(0, &dev->hw_lock))\n		atomic_inc(&dev->watchdog_cnt);\n	if (dev->hrvc)\n		s5p_mfc_hrvc_watchdog(dev, atomic_read(&dev->watchdog_cnt));\n"),
 ("/* Interrupt processing */\nstatic irqreturn_t s5p_mfc_irq(int irq, void *priv)\n{\n	struct s5p_mfc_dev *dev = priv;\n	struct s5p_mfc_ctx *ctx;\n",
  "/* Interrupt processing */\nstatic irqreturn_t s5p_mfc_irq(int irq, void *priv)\n{\n	struct s5p_mfc_dev *dev = priv;\n\n	return dev->hrvc ? s5p_mfc_hrvc_irq(dev) : s5p_mfc_handle_irq(dev);\n}\n\n"
  "irqreturn_t s5p_mfc_handle_irq(struct s5p_mfc_dev *dev)\n{\n	struct s5p_mfc_ctx *ctx;\n"),
 ("	/* Load firmware if this is the first instance */\n	if (dev->num_inst == 1) {\n",
  "	/* Load firmware if this is the first instance */\n	if (dev->num_inst == 1) {\n"
  "		/* J3: the Exynos 7570 has no RISC to boot, so without the firmware runner there is no decoder */\n"
  "		if (IS_MFCV10(dev)) {\n			ret = s5p_mfc_hrvc_param ? s5p_mfc_hrvc_prepare(dev) : -ENODEV;\n"
  "			if (ret)\n				goto err_ctrls_setup;\n			dev->hrvc = true;\n			dev->curr_ctx = ctx->num;\n"
  "			dev->hw_lock = 0;\n			dev->ctx_work_bits = 0;\n			atomic_set(&dev->watchdog_cnt, 0);\n			s5p_mfc_init_regs(dev);\n		}\n"),
])
print("ok")
