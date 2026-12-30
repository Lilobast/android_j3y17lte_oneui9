#!/usr/bin/env python3
"""J3: memory clock back to the boot value (666 MHz, stock maximum) after a sleep; the chip's table resumes it at 415 MHz.
Does nothing when the registers already show the boot value. Off switch: j3_memresume.off=1. usage: kernel-memresume.py <kernel tree>. NOT TESTED ON A PHONE YET."""
import sys
t = sys.argv[1]; d = t + '/drivers/soc/samsung/pwrcal/'
open(d + 'S5E7570/j3-memresume.c', 'w', newline='\n').write(r'''// SPDX-License-Identifier: GPL-2.0
/* J3 2017: memory clock after a sleep back to what it was at boot. Never above that. Off: j3_memresume.off=1 */
#include <linux/module.h>
#include <linux/suspend.h>
#include "../pwrcal.h"
#include "../pwrcal-env.h"
#include "../pwrcal-clk.h"
#include "../pwrcal-dfs.h"
#include "../pwrcal-vclk.h"
#include "S5E7570-vclk.h"

extern struct vclk *cal_get_vclk(unsigned int id);
extern int cal_dfs_set_rate(unsigned int id, unsigned long rate);

static bool off;
module_param(off, bool, 0644);
static unsigned long boot_khz;
module_param(boot_khz, ulong, 0444);
static unsigned int fixed;
module_param(fixed, uint, 0444);

static unsigned long j3_mem_hw(bool store)	/* from the registers; cal_dfs_get_rate() only returns the stored value */
{
	struct pwrcal_vclk_dfs *dfs = container_of(cal_get_vclk(dvfs_mif), struct pwrcal_vclk_dfs, vclk);
	unsigned long f, r;

	spin_lock_irqsave(dfs->lock, f);
	r = dfs->table->private_getrate(dfs->table);
	if (store && r)
		dfs->vclk.vfreq = r;
	spin_unlock_irqrestore(dfs->lock, f);
	return r;
}

static int j3_memresume(struct notifier_block *n, unsigned long e, void *p)
{
	unsigned long r;

	if (e != PM_POST_SUSPEND || off || !boot_khz)
		return NOTIFY_DONE;
	r = j3_mem_hw(true);
	if (r && r < boot_khz) {
		cal_dfs_set_rate(dvfs_mif, boot_khz);
		if (!fixed++)
			pr_info("j3-memresume: memory %lu -> %lu kHz after sleep\n", r, j3_mem_hw(false));
	}
	return NOTIFY_DONE;
}
static struct notifier_block j3_memresume_nb = { .notifier_call = j3_memresume };

static int __init j3_memresume_init(void)
{
	boot_khz = j3_mem_hw(false);
	if (boot_khz != 666000)		/* only the known case */
		boot_khz = 0;
	return register_pm_notifier(&j3_memresume_nb);
}
late_initcall(j3_memresume_init);
MODULE_LICENSE("GPL v2");
''')
s = open(d + 'Makefile').read()
if 'j3-memresume' not in s:
    open(d + 'Makefile', 'a', newline='\n').write('\nobj-$(CONFIG_SOC_EXYNOS7570) += S5E7570/j3-memresume.o\n')
print('ok')
