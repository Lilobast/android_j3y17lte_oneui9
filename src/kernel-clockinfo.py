# kernel-clockinfo.py <kernel>: two log lines at start (read only) for tester reports: chip version / voltage group, and the clocks the bootloader left (memory!)
import sys
r=sys.argv[1]+'/'
p=r+'drivers/soc/samsung/pwrcal/S5E7570/S5E7570-asv.c'; s=open(p).read()
if 'j3-clock' not in s:
    a='\tasv_set_freq_limit();\n}'; assert s.count(a)==1
    s=s.replace(a,'\tpr_info("j3-clock: chip table %u fused %u groups cpu %u%+d gpu %u%+d mem %u%+d\\n", asv_tbl_info.asv_table_ver, asv_tbl_info.fused_grp,\n\t\tasv_tbl_info.cpucl0_asv_group, asv_tbl_info.cpucl0_modified_group, asv_tbl_info.g3d_asv_group, asv_tbl_info.g3d_modified_group,\n\t\tasv_tbl_info.mif_asv_group, asv_tbl_info.mif_modified_group);\n'+a); open(p,'w').write(s)
p=r+'drivers/cpufreq/j3-cpufreq.c'; s=open(p).read()
if 'j3-clock' not in s:
    a='\tpr_info("j3-cpufreq: %d levels, boot %u kHz (voltage fixed at boot level)\\n", k, j3_boot_khz);\n'; assert s.count(a)==1
    s=s.replace(a,a+'\tpr_info("j3-clock: cpu %u mem %lu bus %lu kHz\\n", j3_boot_khz, cal_dfs_get_rate(dvfs_mif), cal_dfs_get_rate(dvfs_int));\n'); open(p,'w').write(s)
print('ok')
