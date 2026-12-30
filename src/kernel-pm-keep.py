# pm-keep.py <kernel tree>: test switches for sleep with the Wi-Fi/Bluetooth chip (j3_pm.keep, bits; default 2 = proven fix, 0 = old behaviour)
#  1 = after waking, switch the three memory bridges (Wi-Fi/Bluetooth, GNSS, modem) back on: the stock table clears them on the way in and never sets them again
#  2 = never switch those bridges off;  4 = memory interface stays on during the sleep
import sys
p=sys.argv[1]+'/drivers/soc/samsung/j3-pm.c'; s=open(p).read()
if 'j3_keep' in s: print('already'); sys.exit()
def once(a,b):
    global s
    assert s.count(a)==1,(s.count(a),a[:60]); s=s.replace(a,b)
once('static inline void j3_step(u32 step)\n','''/* see oneui9/src/kernel-pm-keep.py */
static unsigned int j3_keep = 2;	/* bit 2 proven on the phone 2026-12-26: without it the Wi-Fi/Bluetooth chip is dead after one sleep */
module_param_named(keep, j3_keep, uint, 0644);
static void __iomem *j3_mif;			/* CMU_MIF 0x10460000 */
static const u16 j3_qch[] = { 0x201C, 0x202C, 0x2028 };	/* ASYNCM_LH WFBT, GNSS, CP */
static u32 j3_qch_was[ARRAY_SIZE(j3_qch)];
#define PMU_MIF_CONFIG		0x240	/* CENTRAL_SEQ_MIF_CONFIGURATION, bit 16 = 0: memory interface goes down */
#define PMU_WIFI_CTRL_NS	0x140
#define PMU_WIFI_CTRL_S		0x144

static void j3_qch_put(const char *when)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(j3_qch); i++) {
		pr_info("j3-pm: bridge 0x%x: 0x%08x, before sleep 0x%08x (%s)\\n", j3_qch[i], readl(j3_mif + j3_qch[i]), j3_qch_was[i], when);
		if (j3_keep & 3)
			writel(j3_qch_was[i], j3_mif + j3_qch[i]);
	}
}

static inline void j3_step(u32 step)
''')
once('		int ret = cal_pm_enter(J3_SYSMODE);\n','''		int i, ret;

		for (i = 0; i < ARRAY_SIZE(j3_qch); i++)
			j3_qch_was[i] = readl(j3_mif + j3_qch[i]);
		pr_info("j3-pm: keep %u, MIF config 0x%x, option 0x%x, wifi 0x%x 0x%x\\n", j3_keep, j3_pmu_rd(PMU_MIF_CONFIG), j3_pmu_rd(0x248), j3_pmu_rd(PMU_WIFI_CTRL_NS), j3_pmu_rd(PMU_WIFI_CTRL_S));
		ret = cal_pm_enter(J3_SYSMODE);
		if (j3_keep & 2)
			j3_qch_put("entry");
		if (j3_keep & 4)
			j3_pmu_wr(PMU_MIF_CONFIG, j3_pmu_rd(PMU_MIF_CONFIG) | BIT(16));
''')
once('			cal_pm_exit(J3_SYSMODE);\n	}\n','''			cal_pm_exit(J3_SYSMODE);
		j3_qch_put("resume");
		pr_info("j3-pm: after: MIF config 0x%x, wifi 0x%x 0x%x\\n", j3_pmu_rd(PMU_MIF_CONFIG), j3_pmu_rd(PMU_WIFI_CTRL_NS), j3_pmu_rd(PMU_WIFI_CTRL_S));
	}
''')
once('		if (!j3_pmu)\n			return -ENOMEM;\n','''		j3_mif = ioremap(0x10460000, SZ_16K);
		if (!j3_pmu || !j3_mif)
			return -ENOMEM;
''')
open(p,'w').write(s); print('changed')
# Wi-Fi/Bluetooth chip may wake the phone (idea: LineageOS 24, kfix/wlbt-wake.py); here switched only around each sleep, so it can be tried at runtime: scsc_platform_mif.j3_wlbt_wake
p=sys.argv[1]+'/drivers/misc/samsung/scsc/platform_mif.c'; s=open(p).read(); assert 'j3_wlbt_wake' not in s
once('int platform_mif_suspend(struct scsc_mif_abs *interface)\n{\n','''static bool j3_wlbt_wake;
module_param(j3_wlbt_wake, bool, 0644);
static bool j3_wlbt_wake_on;

static void j3_wlbt_set_wake(struct platform_mif *platform, bool on)
{
	int r = 0, r2 = 0;

	if (on == j3_wlbt_wake_on)
		return;
	r = irq_set_irq_wake(platform->wlbt_irq[PLATFORM_MIF_MBOX].irq_num, on);
	r2 = irq_set_irq_wake(platform->wlbt_irq[PLATFORM_MIF_WDOG].irq_num, on);
	j3_wlbt_wake_on = on;
	dev_info(platform->dev, "j3: chip %s the phone (%d %d)\\n", on ? "wakes" : "no longer wakes", r, r2);
}

int platform_mif_suspend(struct scsc_mif_abs *interface)
{
''')
once('	platform_mif_reg_save(platform);\n\n	return r;\n','	platform_mif_reg_save(platform);\n	if (!r)\n		j3_wlbt_set_wake(platform, j3_wlbt_wake);\n\n	return r;\n')
once('	platform_mif_reg_restore(platform);\n\n	/* Clear WIFI','	platform_mif_reg_restore(platform);\n	j3_wlbt_set_wake(platform, false);\n\n	/* Clear WIFI')
open(p,'w').write(s); print('wake switch added')
