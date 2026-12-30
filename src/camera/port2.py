import re,os
os.chdir(os.path.expanduser('~/oneui9/kernel/cam/drivers/media/platform/exynos/fimc-is2'))
def sub(f,pairs):
    s=open(f,errors='surrogateescape').read()
    for a,b in pairs:
        if a not in s: print('NOT FOUND',f,repr(a[:60])); continue
        s=s.replace(a,b)
    open(f,'w',errors='surrogateescape').write(s)
sub('fimc-is-binary.c',[
 ('if (vfs_getattr(&file->f_path, &st))','if (vfs_getattr(&file->f_path, &st, STATX_SIZE, AT_STATX_SYNC_AS_STAT))'),
 ('	int ret;\n\n	size = get_file_size(fp);','	loff_t pos = 0;\n	ssize_t ret;\n\n	size = get_file_size(fp);'),
 ('ret = kernel_read(fp, 0, buf, size);','ret = kernel_read(fp, buf, size, &pos);'),
 ('		return ret;\n	}\n\n	bin->data = buf;','		return ret < 0 ? ret : -EIO;\n	}\n\n	bin->data = buf;'),
 ('		ret = kernel_write(fp, buf, count, pos);\n		if (ret > 0) {\n			pos += ret;\n','		ret = kernel_write(fp, buf, count, &pos);\n		if (ret > 0) {\n'),
])
sub('fimc-is-time.c',[('do_posix_clock_monotonic_gettime(&curtime)','ktime_get_ts(&curtime)'),
  ('curtime = ktime_to_timespec(ktime_get_boottime());','curtime = ktime_to_timespec(ktime_get_boottime());')])
s=open('include/exynos_mc.h').read()
i=s.index('/* print entity information for debug*/'); j=s.index('#endif',i); s=s[:i]+s[j:]; open('include/exynos_mc.h','w').write(s)
sub('include/exynos-fimc-is.h',[('#include <linux/clk-private.h>\n','#include <linux/clk.h>\n#include <linux/clk-provider.h>\n')])
sub('sensor/module_framework/fimc-is-device-sensor-peri.h',[('<linux/muic/muic.h>','<linux/muic/common/muic.h>'),('<linux/muic/muic_notifier.h>','<linux/muic/common/muic_notifier.h>')])
os.system("grep -rl 'enum v4l2_mbus_pixelcode' . | xargs sed -i 's/enum v4l2_mbus_pixelcode/u32/g'")
