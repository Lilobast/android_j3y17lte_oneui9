#!/usr/bin/env python3
"""J3 2017 CPU turbo, user's wish of 27 Dec 2026 for their own phone: 1586 MHz in general, 1690 MHz in short bursts, less when warm.
After cpu-stock-max.py + cpu-sleep-safe.py. usage: kernel-turbo.py <kernel tree>.  On: stock_max=1, then echo 1 > /sys/module/j3_cpufreq/parameters/turbo
Voltage = this chip's own table value (hard limit 1050 mV), raised only while the clock is above 1430 MHz. Off at start. Never in a tester image."""
import sys
p = sys.argv[1] + '/drivers/cpufreq/j3-cpufreq.c'; s = open(p).read()
if 'j3_turbo_work' in s: print('already'); sys.exit()
assert 'stock_max' in s and 'j3_cpufreq_resume' in s and 'above_khz' not in s
def once(a, b):
    global s
    assert s.count(a) == 1, (s.count(a), a[:80]); s = s.replace(a, b)
once('kcalloc(J3_CL0_MIN_IDX - J3_CL0_MAX_IDX + 2,', 'kcalloc(J3_CL0_MIN_IDX - J3_CL0_MAX_IDX + 4,')
once('	for (i = J3_CL0_MAX_IDX; i <= J3_CL0_MIN_IDX; i++) {\n		if (rates[i] > j3_boot_khz && (i != J3_CL0_MAX_IDX ||', '	for (i = J3_CL0_MAX_IDX - 2; i <= J3_CL0_MIN_IDX; i++) {\n		if (rates[i] > j3_boot_khz && i >= J3_CL0_MAX_IDX && (i != J3_CL0_MAX_IDX ||')
# voltage follows the clock above Samsung's limit: up before the clock, down after it
once('''	if (!dvs || !j3_rdev) {
		ret = cal_dfs_set_rate(dvfs_cpucl0, khz) < 0 ? -EIO : 0;
''', '''	if (!dvs || !j3_rdev) {
		int hi = j3_stock_khz && khz > j3_stock_khz ? j3_turbo_uv(j3_freq_table[index].driver_data) : 0;

		if (hi < 0 || (hi && (!j3_rdev || (hi > j3_cur_uv && j3_buck1_set(hi))))) {
			mutex_unlock(&j3_dvs_lock);
			return -EIO;
		}
		ret = cal_dfs_set_rate(dvfs_cpucl0, khz) < 0 ? -EIO : 0;
		if (!ret && j3_rdev && j3_base_uv && j3_cur_uv > max(hi, j3_base_uv))
			j3_buck1_set(max(hi, j3_base_uv));
''')
once('static int j3_cpufreq_target_index(struct cpufreq_policy *policy, unsigned int index)\n', '''#define J3_TURBO_MAX_UV	1050000
static int j3_turbo_uv(int idx)		/* table voltage of a step above 1430 MHz, or an error */
{
	int uv = idx < j3_asv_n ? j3_asv_uv[idx] : 0;

	return uv >= j3_base_uv && j3_base_uv && uv <= J3_TURBO_MAX_UV ? uv : -ERANGE;
}

static int j3_cpufreq_target_index(struct cpufreq_policy *policy, unsigned int index)
''')
once('	if (on == stock_max)\n		return 0;\n', '	if (on == stock_max)\n		return 0;\n	if (j3_turbo)\n		return -EBUSY;	/* turbo = 0 first */\n')
once('static bool stock_max;\n', 'static bool stock_max, j3_turbo;\n')
once('''		ret = cal_dfs_set_rate(dvfs_cpucl0, j3_boot_khz) < 0 ? -EIO : 0;
	mutex_unlock(&j3_dvs_lock);
	return ret;
}
''', '''		ret = cal_dfs_set_rate(dvfs_cpucl0, j3_boot_khz) < 0 ? -EIO : 0;
	if (!ret && !dvs && j3_rdev && j3_base_uv && j3_cur_uv > j3_base_uv)
		j3_buck1_set(j3_base_uv);
	mutex_unlock(&j3_dvs_lock);
	return ret;
}
''')
once('static int j3_cpufreq_init(struct cpufreq_policy *policy)\n', '''/*
 * Turbo: 1586 MHz as long as the chip is below warm_mc, 1690 MHz only while there is burst time left and the chip is below burst_mc.
 * Burst time is used up at 1690 MHz and comes back at a quarter of that speed below it. The work is deferrable: an idle phone isn't woken.
 */
#define J3_TURBO_KHZ	1586000
#define J3_BURST_KHZ	1690000
#define J3_TICK_MS	100
static uint burst_ms = 2000, burst_mc = 60000, warm_mc = 68000, j3_left_ms, n_burst, n_warm, turbo_top = J3_BURST_KHZ;
module_param(burst_ms, uint, 0644);
module_param(burst_mc, uint, 0644);
module_param(warm_mc, uint, 0644);
module_param(turbo_top, uint, 0644);	/* 1586000 = no bursts */
module_param(n_burst, uint, 0444);
module_param(n_warm, uint, 0444);
static bool j3_warm;
static void j3_turbo_fn(struct work_struct *w);
static DECLARE_DEFERRABLE_WORK(j3_turbo_work, j3_turbo_fn);

static void j3_turbo_fn(struct work_struct *w)
{
	struct thermal_zone_device *z = thermal_zone_get_zone_by_name("soc");
	unsigned int top, was, khz, wmax = min(warm_mc, 75000U);
	int t;

	if (IS_ERR(z) || thermal_zone_get_temp(z, &t))
		t = 999000;		/* unknown = warm */
	mutex_lock(&j3_dvs_lock);
	if (!j3_turbo || !stock_max) {
		mutex_unlock(&j3_dvs_lock);
		return;
	}
	khz = (unsigned int)cal_dfs_get_rate(dvfs_cpucl0);
	if (khz >= J3_BURST_KHZ) {
		j3_left_ms -= min_t(uint, j3_left_ms, J3_TICK_MS);
		n_burst++;
	} else {
		j3_left_ms = min(j3_left_ms + J3_TICK_MS / 4, min(burst_ms, 10000U));
	}
	was = j3_top_khz;
	if (t >= (int)wmax && !j3_warm) {
		j3_warm = true;
		n_warm++;
	} else if (t < (int)wmax - 4000) {
		j3_warm = false;
	}
	if (j3_warm)
		top = j3_stock_khz;
	else if (turbo_top < J3_BURST_KHZ || t >= (int)burst_mc || !j3_left_ms || (was < J3_BURST_KHZ && j3_left_ms < min(burst_ms, 10000U) / 4))
		top = J3_TURBO_KHZ;
	else
		top = J3_BURST_KHZ;
	j3_top_khz = top;
	mutex_unlock(&j3_dvs_lock);
	if (top != was)
		cpufreq_update_policy(0);
	schedule_delayed_work(&j3_turbo_work, msecs_to_jiffies(J3_TICK_MS));
}

static int j3_turbo_set(const char *val, const struct kernel_param *kp)
{
	int i, found = 0, ret;
	bool on;

	ret = kstrtobool(val, &on);
	if (ret)
		return ret;
	if (on == j3_turbo)
		return 0;
	if (on) {
		if (!stock_max || !j3_rdev || dvs)
			return -EPERM;
		for (i = 0; j3_freq_table[i].frequency != CPUFREQ_TABLE_END; i++)
			if ((j3_freq_table[i].frequency == J3_TURBO_KHZ || j3_freq_table[i].frequency == J3_BURST_KHZ) &&
			    j3_turbo_uv(j3_freq_table[i].driver_data) > 0)
				found++;
		if (found != 2)
			return -ERANGE;		/* this chip needs more than 1050 mV */
		j3_left_ms = 0;
		j3_warm = false;
		j3_turbo = true;
		schedule_delayed_work(&j3_turbo_work, 0);
	} else {
		mutex_lock(&j3_dvs_lock);
		j3_turbo = false;
		j3_top_khz = j3_stock_khz;
		mutex_unlock(&j3_dvs_lock);
		cancel_delayed_work_sync(&j3_turbo_work);
		cpufreq_update_policy(0);	/* clock down, the voltage follows */
	}
	pr_info("j3-cpufreq: turbo %d\\n", on);
	return 0;
}
static const struct kernel_param_ops j3_turbo_ops = { .set = j3_turbo_set, .get = param_get_bool };
module_param_cb(turbo, &j3_turbo_ops, &j3_turbo, 0644);
static int j3_volt_get(char *b, const struct kernel_param *kp)
{
	return scnprintf(b, PAGE_SIZE, "%d uV, top %u, now %lu, burst left %u ms\\n", j3_cur_uv, j3_top_khz, cal_dfs_get_rate(dvfs_cpucl0), j3_left_ms);
}
static const struct kernel_param_ops j3_volt_ops = { .get = j3_volt_get };
module_param_cb(turbo_state, &j3_volt_ops, NULL, 0444);

static int j3_cpufreq_init(struct cpufreq_policy *policy)
''')
once('#include <linux/cpufreq.h>\n', '#include <linux/cpufreq.h>\n#include <linux/thermal.h>\n#include <linux/workqueue.h>\n')
open(p, 'w').write(s); print('changed')
