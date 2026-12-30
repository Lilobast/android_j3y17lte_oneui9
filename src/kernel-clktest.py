#!/usr/bin/env python3
"""TEST ONLY: runtime switch for the memory clock (666/700/830 MHz) and the shared clock of the GPU (830..900 MHz) on the J3 (S5E7570).
Never changes a voltage, always starts at stock values. usage: kernel-clktest.py <kernel tree>"""
import sys, os
t = sys.argv[1]; d = t + '/drivers/soc/samsung/pwrcal/S5E7570/'
SRC = r'''// SPDX-License-Identifier: GPL-2.0
/*
 * J3 2017 clock test, off unless written to:
 *   /sys/module/j3_clktest/parameters/mem_khz  666000 | 700000 | 830000 (levels of the chip's own table, same timings for all of them)
 *   /sys/module/j3_clktest/parameters/gpu_m    255 (stock, 828.75 MHz) .. 277 (900.25 MHz), only without modem
 *   /sys/module/j3_clktest/parameters/hold_s   back to stock after this many seconds without a new write (default 60)
 * No voltage is ever changed: BUCK1 must read at least 893 mV. Back to stock: too warm, before sleep, hold time over. A reset also starts at stock.
 */
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/suspend.h>
#include <linux/thermal.h>
#include <linux/regulator/consumer.h>
#include <linux/workqueue.h>
#include <linux/irqflags.h>
#include <linux/io.h>
#include "../pwrcal.h"
#include "../pwrcal-env.h"
#include "../pwrcal-clk.h"
#include "../pwrcal-dfs.h"
#include "../pwrcal-vclk.h"
#include "../pwrcal-rae.h"
#include "S5E7570-cmusfr.h"
#include "S5E7570-vclk.h"

#undef pr_fmt
#define pr_fmt(f) "j3-clktest: " f
#define J3_STOCK_KHZ	666000
#define J3_STOCK_M	255
#define J3_MAX_M	277
#define J3_MIN_UV	893000
#define J3_MAX_MC	72000
#define J3_PLL_M(v)	(((v) >> 16) & 0x3ff)

extern struct vclk *cal_get_vclk(unsigned int id);
extern int cal_dfs_set_rate(unsigned int id, unsigned long rate);
extern bool j3_modem_enabled;

static DEFINE_MUTEX(j3_lock);
static uint mem_khz = J3_STOCK_KHZ, gpu_m = J3_STOCK_M, hold_s = 60;
module_param(hold_s, uint, 0644);
static unsigned long j3_until;
static void j3_watch(struct work_struct *w);
static DECLARE_DELAYED_WORK(j3_work, j3_watch);

static unsigned long j3_hw_khz(void)	/* from the registers, not the stored value */
{
	struct pwrcal_vclk_dfs *dfs = container_of(cal_get_vclk(dvfs_mif), struct pwrcal_vclk_dfs, vclk);
	unsigned long f, r;

	spin_lock_irqsave(dfs->lock, f);
	r = dfs->table->private_getrate(dfs->table);
	spin_unlock_irqrestore(dfs->lock, f);
	return r;
}

static int j3_state(char *b, const struct kernel_param *kp)
{
	return scnprintf(b, PAGE_SIZE, "hw %lu stored %lu ctrl %08x %08x pause %08x phy %08x %08x stat %08x %08x busd %08x stat %08x pll0 %08x\n",
		j3_hw_khz(), cal_get_vclk(dvfs_mif)->vfreq, pwrcal_readl(DREX_FREQ_CTRL0), pwrcal_readl(DREX_FREQ_CTRL1), pwrcal_readl(PAUSE),
		pwrcal_readl(CLK_CON_MUX_CLK_MIF_PHY_CLK_A), pwrcal_readl(CLK_CON_MUX_CLK_MIF_PHY_CLK_B),
		pwrcal_readl(CLK_STAT_MUX_CLK_MIF_PHY_CLK_A), pwrcal_readl(CLK_STAT_MUX_CLK_MIF_PHY_CLK_B),
		pwrcal_readl(CLK_CON_MUX_CLK_MIF_BUSD), pwrcal_readl(CLK_STAT_MUX_CLK_MIF_BUSD), pwrcal_readl(SHARED0_PLL_CON0));
}
static const struct kernel_param_ops j3_state_ops = { .get = j3_state };
module_param_cb(state, &j3_state_ops, NULL, 0444);

static int j3_temp(void)
{
	struct thermal_zone_device *z = thermal_zone_get_zone_by_name("soc");
	int t;

	return IS_ERR(z) || thermal_zone_get_temp(z, &t) ? 999000 : t;
}

static int j3_safe(void)
{
	struct regulator *r = regulator_get(NULL, "BUCK1");
	int uv, t = j3_temp();

	if (IS_ERR_OR_NULL(r))
		return -ENODEV;
	uv = regulator_get_voltage(r);
	regulator_put(r);
	if (uv < J3_MIN_UV || uv > 1050000 || t > J3_MAX_MC) {
		pr_err("refused: BUCK1 %d uV, %d mC\n", uv, t);
		return -EPERM;
	}
	return 0;
}

static int j3_mem(unsigned int khz)	/* j3_lock held */
{
	struct vclk *v = cal_get_vclk(dvfs_mif);
	unsigned long hw = j3_hw_khz();
	int ret;

	if (!hw) {
		pr_err("memory clock not readable, nothing changed\n");
		return -EIO;
	}
	v->vfreq = hw;
	if (hw == khz)
		goto done;
	ret = cal_dfs_set_rate(dvfs_mif, khz);
	if (ret < 0 || j3_hw_khz() != khz) {
		pr_err("memory %lu -> %u failed (%d), now %lu\n", hw, khz, ret, j3_hw_khz());
		return -EIO;
	}
	pr_info("memory %lu -> %u kHz\n", hw, khz);
done:
	mem_khz = khz;
	return 0;
}

static int j3_gpu(unsigned int m)	/* j3_lock held; the PLL is only changed while all its users run from the 26 MHz crystal */
{
	unsigned int v = pwrcal_readl(SHARED0_PLL_CON0), mux = pwrcal_readl(CLK_CON_MUX_SHARED0_PLL);
	unsigned long f;
	int i, ok = 0;

	if (J3_PLL_M(v) == m) {
		gpu_m = m;
		return 0;
	}
	if ((v & 0xffff) != 0x0400 || !(mux & BIT(12)))	/* p 4, s 0, source = PLL */
		return -EIO;
	local_irq_save(f);
	pwrcal_writel(CLK_CON_MUX_SHARED0_PLL, mux & ~BIT(12));
	for (i = 0; i < 200 && (pwrcal_readl(CLK_STAT_MUX_SHARED0_PLL) >> 12 & 3) != 1; i++)
		udelay(1);
	if (i < 200) {
		pwrcal_writel(SHARED0_PLL_CON0, (v & ~(0x3ff << 16)) | m << 16);
		udelay(20);
		for (i = 0; i < 1000 && !(pwrcal_readl(SHARED0_PLL_CON0) & BIT(29)); i++)
			udelay(1);
		ok = i < 1000;
		if (!ok) {
			pwrcal_writel(SHARED0_PLL_CON0, v);
			udelay(500);
		}
	}
	pwrcal_writel(CLK_CON_MUX_SHARED0_PLL, mux);
	local_irq_restore(f);
	if (ok)
		gpu_m = m;
	pr_info("shared clock 0: m %u -> %u %s, con0 %08x mux %08x stat %08x\n", J3_PLL_M(v), m, ok ? "ok" : "FAILED, kept",
		pwrcal_readl(SHARED0_PLL_CON0), pwrcal_readl(CLK_CON_MUX_SHARED0_PLL), pwrcal_readl(CLK_STAT_MUX_SHARED0_PLL));
	return ok ? 0 : -EIO;
}

static void j3_stock(const char *why)	/* j3_lock held */
{
	if (mem_khz > J3_STOCK_KHZ || gpu_m > J3_STOCK_M)
		pr_info("back to stock: %s\n", why);
	if (gpu_m > J3_STOCK_M)
		j3_gpu(J3_STOCK_M);
	if (mem_khz > J3_STOCK_KHZ)
		j3_mem(J3_STOCK_KHZ);
}

static void j3_watch(struct work_struct *w)
{
	mutex_lock(&j3_lock);
	if (j3_temp() > J3_MAX_MC)
		j3_stock("too warm");
	else if (time_after(jiffies, j3_until))
		j3_stock("hold time over");
	if (mem_khz > J3_STOCK_KHZ || gpu_m > J3_STOCK_M)
		schedule_delayed_work(&j3_work, HZ / 2);
	mutex_unlock(&j3_lock);
}

static void j3_arm(void)
{
	j3_until = jiffies + clamp(hold_s, 5U, 900U) * HZ;
	mod_delayed_work(system_wq, &j3_work, HZ / 2);
}

static int j3_mem_set(const char *s, const struct kernel_param *kp)
{
	unsigned int k;
	int ret = kstrtouint(s, 0, &k);

	if (ret)
		return ret;
	if (k != 666000 && k != 700000 && k != 830000)
		return -EINVAL;
	mutex_lock(&j3_lock);
	if (k == 830000 && gpu_m != J3_STOCK_M)	/* 830 uses the same shared clock */
		ret = -EBUSY;
	else if (k > J3_STOCK_KHZ)
		ret = j3_safe();
	if (!ret)
		ret = j3_mem(k);
	j3_arm();
	mutex_unlock(&j3_lock);
	return ret;
}
static const struct kernel_param_ops j3_mem_ops = { .set = j3_mem_set, .get = param_get_uint };
module_param_cb(mem_khz, &j3_mem_ops, &mem_khz, 0644);

static int j3_gpu_set(const char *s, const struct kernel_param *kp)
{
	unsigned int m;
	int ret = kstrtouint(s, 0, &m);

	if (ret)
		return ret;
	if (m < J3_STOCK_M || m > J3_MAX_M)
		return -EINVAL;
	mutex_lock(&j3_lock);
	if (m > J3_STOCK_M) {
		if (j3_modem_enabled || mem_khz == 830000 || m > gpu_m + 6)	/* modem would run faster too; small steps only */
			ret = -EBUSY;
		else
			ret = j3_safe();
	}
	if (!ret)
		ret = j3_gpu(m);
	j3_arm();
	mutex_unlock(&j3_lock);
	return ret;
}
static const struct kernel_param_ops j3_gpu_ops = { .set = j3_gpu_set, .get = param_get_uint };
module_param_cb(gpu_m, &j3_gpu_ops, &gpu_m, 0644);

static int j3_pm(struct notifier_block *n, unsigned long e, void *p)
{
	mutex_lock(&j3_lock);
	if (e == PM_SUSPEND_PREPARE)
		j3_stock("sleep");
	else if (e == PM_POST_SUSPEND)
		pr_info("after sleep: memory %lu kHz, phy stat %08x %08x\n", j3_hw_khz(),
			pwrcal_readl(CLK_STAT_MUX_CLK_MIF_PHY_CLK_A), pwrcal_readl(CLK_STAT_MUX_CLK_MIF_PHY_CLK_B));
	mutex_unlock(&j3_lock);
	return NOTIFY_DONE;
}
static struct notifier_block j3_pm_nb = { .notifier_call = j3_pm };

static int __init j3_clktest_init(void)
{
	pr_info("TEST kernel, memory %lu kHz, everything at stock\n", j3_hw_khz());
	return register_pm_notifier(&j3_pm_nb);
}
late_initcall_sync(j3_clktest_init);
MODULE_LICENSE("GPL v2");
'''
open(d + 'j3-clktest.c', 'w', newline='\n').write(SRC)
m = t + '/drivers/soc/samsung/pwrcal/Makefile'; s = open(m).read()
if 'j3-clktest' not in s:
    open(m, 'a', newline='\n').write('\nobj-y += S5E7570/j3-clktest.o\n')
g = t + '/drivers/misc/j3_modem/j3_modem_gate.c'; s = open(g).read(); n = s.replace('static bool j3_modem_enabled', 'bool j3_modem_enabled', 1)
open(g, 'w', newline='\n').write(n)
print('clktest added', 'static bool j3_modem_enabled' not in n)
