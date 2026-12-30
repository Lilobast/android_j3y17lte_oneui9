# cpu-sleep-safe.py <kernel tree> (after cpu-stock-max.py): sleep with the start clock, check BUCK1 after waking before 1430 MHz is used again
import sys
p = sys.argv[1] + '/drivers/cpufreq/j3-cpufreq.c'; s = open(p).read()
if 'j3_cpufreq_resume' in s: print('already'); sys.exit()
a = 'static struct cpufreq_driver j3_cpufreq_driver = {\n'; assert s.count(a) == 1
s = s.replace(a, '''/* before sleep: down to the start clock, which is fine at the start voltage too */
static int j3_cpufreq_suspend(struct cpufreq_policy *policy)
{
	int ret = 0;

	mutex_lock(&j3_dvs_lock);
	if ((unsigned int)cal_dfs_get_rate(dvfs_cpucl0) > j3_boot_khz)
		ret = cal_dfs_set_rate(dvfs_cpucl0, j3_boot_khz) < 0 ? -EIO : 0;
	mutex_unlock(&j3_dvs_lock);
	return ret;
}

/* after sleep: does BUCK1 still have the voltage we set? If not, set it again; if that fails, stay at the start clock */
static int j3_cpufreq_resume(struct cpufreq_policy *policy)
{
	const struct regulator_desc *d;
	int sel, uv, ret = 0;

	mutex_lock(&j3_dvs_lock);
	if (j3_rdev) {
		d = j3_rdev->desc;
		sel = d->ops->get_voltage_sel(j3_rdev);
		uv = sel < 0 ? -1 : (int)(d->min_uV + sel * d->uV_step);
		if (uv != j3_cur_uv) {
			int want = j3_cur_uv;

			pr_warn("j3-cpufreq: BUCK1 at %d uV after sleep, expected %d\\n", uv, want);
			j3_cur_uv = uv < 0 ? 0 : uv;
			ret = j3_buck1_set(want);
			if (ret) {
				pr_err("j3-cpufreq: BUCK1 not restored (%d), staying at %u kHz\\n", ret, j3_boot_khz);
				j3_top_khz = j3_boot_khz;
			}
		}
	}
	mutex_unlock(&j3_dvs_lock);
	return 0;
}

''' + a)
b = '	.attr = cpufreq_generic_attr,\n'; assert s.count(b) == 1
s = s.replace(b, '	.suspend = j3_cpufreq_suspend,\n	.resume = j3_cpufreq_resume,\n' + b); open(p, 'w').write(s); print('changed')
