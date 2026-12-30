# cpu-stock-max.py <kernel tree>: Samsung's highest CPU step (1430 MHz) as a runtime switch, off by default.
#   echo 1 > /sys/module/j3_cpufreq/parameters/stock_max     (0 = back to the start clock and start voltage)
# Stock (TWRP log): CPUFREQ of CL0 max_support_idx 5 = 1430 MHz with this chip's own table voltage (925 mV for version 6 group 9; start = 1378 MHz, 900 mV).
# On: BUCK1 goes to the chip's table voltage for 1430 first (never above max_uv = 950 mV), then the clock is allowed. Off: clock down first, then the voltage.
# Refused if the chip's own table doesn't allow 1430, has no voltage for it, or it would exceed max_uv.
import sys
p = sys.argv[1] + '/drivers/cpufreq/j3-cpufreq.c'; s = open(p).read()
if 'stock_max' in s: print('already'); sys.exit()
def once(a, b):
    global s
    assert s.count(a) == 1, (s.count(a), a[:70]); s = s.replace(a, b)
once('static int j3_boot_uv, j3_cur_uv;\n', 'static int j3_boot_uv, j3_cur_uv;\nstatic int j3_base_uv;			/* fixed voltage while dvs is off: boot, or the 1430 MHz one */\nstatic unsigned int j3_top_khz, j3_stock_khz;	/* highest clock allowed now; stock maximum (0: not on this chip) */\n')
# regulator lookup into its own function
a = s.index('	if (on && !j3_rdev) {\n'); b = s.index('	if (j3_rdev) {\n		/* the current level'); body = s[a:b]
get = body.replace('	if (on && !j3_rdev) {\n', '').rstrip(); assert get.endswith('}'); get = get[:-1].rstrip()
get = get.replace('			mutex_unlock(&j3_dvs_lock);\n', '').replace('ret = j3_rdev->desc', 'int ret = j3_rdev->desc') if False else get.replace('			mutex_unlock(&j3_dvs_lock);\n', '')
get = '\n'.join(l[1:] if l.startswith('\t\t') else l for l in get.split('\n'))
assert get.count('struct regulator *r = regulator_get') == 1
fn = '/* finds BUCK1 and its boot voltage once; j3_dvs_lock held */\nstatic int j3_buck1_get(void)\n{\n	struct regulator *r;\n	int ret;\n\n	if (j3_rdev)\n		return 0;\n' + get.replace('	struct regulator *r = regulator_get(NULL, "BUCK1");\n\n', '	r = regulator_get(NULL, "BUCK1");\n') + '\n	j3_base_uv = j3_boot_uv;\n	return 0;\n}\n\n'
s = s[:a] + '	if (on) {\n		ret = j3_buck1_get();\n		if (ret) {\n			mutex_unlock(&j3_dvs_lock);\n			return ret;\n		}\n	}\n' + s[b:]
once('static bool dvs;\nstatic int j3_dvs_set(', fn + 'static bool dvs;\nstatic int j3_dvs_set(')
once('		int i, uv = j3_boot_uv;\n', '		int i, uv = j3_base_uv;\n')
once('	if (khz > j3_boot_khz)	/* never above the voltage the bootloader set */\n		return -EINVAL;\n', '')
once('	mutex_lock(&j3_dvs_lock);\n	if (!dvs || !j3_rdev) {\n		mutex_unlock(&j3_dvs_lock);\n		return cal_dfs_set_rate(dvfs_cpucl0, khz) < 0 ? -EIO : 0;\n	}\n', '''	mutex_lock(&j3_dvs_lock);
	if (khz > j3_top_khz) {		/* never above what the voltage is set for */
		mutex_unlock(&j3_dvs_lock);
		return -EINVAL;
	}
	if (!dvs || !j3_rdev) {
		ret = cal_dfs_set_rate(dvfs_cpucl0, khz) < 0 ? -EIO : 0;
		mutex_unlock(&j3_dvs_lock);
		return ret;
	}
''')
once('static int j3_cpufreq_init(struct cpufreq_policy *policy)\n', '''static int j3_cpufreq_verify(struct cpufreq_policy *policy)
{
	cpufreq_verify_within_limits(policy, 0, j3_top_khz);
	return cpufreq_generic_frequency_table_verify(policy);
}

static bool stock_max;
static int j3_stock_max_set(const char *val, const struct kernel_param *kp)
{
	unsigned int khz;
	bool on;
	int uv, ret = kstrtobool(val, &on);

	if (ret)
		return ret;
	if (!j3_top_khz || !j3_stock_khz)
		return -ENODEV;		/* too early, or this chip has no higher step */
	uv = j3_asv_uv[J3_CL0_MAX_IDX];
	if (on == stock_max)
		return 0;
	if (on) {
		mutex_lock(&j3_dvs_lock);
		ret = j3_buck1_get();
		if (!ret && (uv < j3_boot_uv - 50000 || uv > (int)max_uv))
			ret = -ERANGE;
		if (!ret && uv > j3_boot_uv)
			ret = j3_buck1_set(uv);
		if (!ret) {
			j3_base_uv = max(uv, j3_boot_uv);
			j3_top_khz = j3_stock_khz;
			stock_max = true;
		}
		mutex_unlock(&j3_dvs_lock);
		if (!ret)
			cpufreq_update_policy(0);
	} else {
		mutex_lock(&j3_dvs_lock);
		j3_top_khz = j3_boot_khz;
		mutex_unlock(&j3_dvs_lock);
		cpufreq_update_policy(0);	/* brings the clock down */
		mutex_lock(&j3_dvs_lock);
		khz = (unsigned int)cal_dfs_get_rate(dvfs_cpucl0);
		if (khz > j3_boot_khz)
			ret = cal_dfs_set_rate(dvfs_cpucl0, j3_boot_khz) < 0 ? -EIO : 0;
		if (!ret) {
			j3_base_uv = j3_boot_uv;
			if (!dvs)
				ret = j3_buck1_set(j3_boot_uv);
			stock_max = false;
		} else {
			j3_top_khz = j3_stock_khz;
		}
		mutex_unlock(&j3_dvs_lock);
	}
	pr_info("j3-cpufreq: stock_max %d: up to %u kHz, now %u kHz at %d uV (%d)\\n", stock_max, j3_top_khz,
		(unsigned int)cal_dfs_get_rate(dvfs_cpucl0), j3_cur_uv, ret);
	return ret;
}
static const struct kernel_param_ops j3_stock_max_ops = { .set = j3_stock_max_set, .get = param_get_bool };
module_param_cb(stock_max, &j3_stock_max_ops, &stock_max, 0644);
MODULE_PARM_DESC(stock_max, "allow Samsung's highest CPU step (1430 MHz) at this chip's own table voltage");

static int j3_cpufreq_init(struct cpufreq_policy *policy)
''')
once('	.verify = cpufreq_generic_frequency_table_verify,\n', '	.verify = j3_cpufreq_verify,\n')
once('		if (rates[i] > j3_boot_khz)\n			continue;\n', '		if (rates[i] > j3_boot_khz && (i != J3_CL0_MAX_IDX || cal_dfs_get_max_freq(dvfs_cpucl0) < rates[i]))\n			continue;\n')
once('	return cpufreq_register_driver(&j3_cpufreq_driver);\n', '''	if (rates[J3_CL0_MAX_IDX] > j3_boot_khz && j3_asv_n > J3_CL0_MAX_IDX &&
	    cal_dfs_get_max_freq(dvfs_cpucl0) >= rates[J3_CL0_MAX_IDX])
		j3_stock_khz = rates[J3_CL0_MAX_IDX];
	j3_top_khz = j3_boot_khz;
	pr_info("j3-cpufreq: stock maximum %u kHz needs %u uV, off (stock_max)\\n", j3_stock_khz, j3_asv_uv[J3_CL0_MAX_IDX]);
	return cpufreq_register_driver(&j3_cpufreq_driver);
''')
open(p, 'w').write(s); print('changed')
