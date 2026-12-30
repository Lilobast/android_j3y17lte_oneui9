# third conversion: remaining 3.18 -> 4.19 differences and the changes for "off unless j3_camera=1"
import os,re,sys
R=os.path.expanduser('~/oneui9/kernel/cam/drivers/media/platform/exynos/fimc-is2/'); bad=0; cache={}
def rd(f):
    if f not in cache: cache[f]=open(R+f,encoding='utf-8',errors='surrogateescape').read()
    return cache[f]
def sub(f,a,b,n=1):
    global bad
    s=rd(f); c=s.count(a)
    if c!=n: print('MISS',f,c,'!=',n,repr(a[:70])); bad+=1; return
    cache[f]=s.replace(a,b)
def rx(f,a,b,n=1,fl=re.M|re.S):
    global bad
    s,c=re.subn(a,b,rd(f),flags=fl)
    if n is not None and c!=n: print('MISSRX',f,c,'!=',n,a[:70]); bad+=1; return
    cache[f]=s
def fmt_op(f,fn,name):
    sub(f,'static const struct v4l2_subdev_video_ops video_ops = {','''static int %s(struct v4l2_subdev *subdev, struct v4l2_subdev_pad_config *cfg,
	struct v4l2_subdev_format *format)
{
	return %s(subdev, &format->format);
}

static const struct v4l2_subdev_pad_ops pad_ops = {
	.set_fmt = %s,
};

static const struct v4l2_subdev_video_ops video_ops = {'''%(name,fn,name))
    rx(f,r'\t\.s_mbus_fmt = \w+,\n','')
    rx(f,r'(\t\.video = &video_ops),?\n',r'\1,\n\t.pad = &pad_ops,\n')
csi='fimc-is-device-csi_v2.c'
fmt_op(csi,'csi_s_format','csi_set_fmt'); fmt_op('fimc-is-device-flite.c','flite_s_format','flite_set_fmt')
for m in '3l2','5e3': fmt_op('sensor/module_framework/modules/fimc-is-device-module-%s.c'%m,'sensor_module_s_format','sensor_module_set_fmt')
sub(csi,'	.s_parm = csi_s_param,\n','	.s_frame_interval = csi_s_frame_interval,\n')
sub(csi,'static const struct v4l2_subdev_pad_ops pad_ops','''static int csi_s_frame_interval(struct v4l2_subdev *subdev, struct v4l2_subdev_frame_interval *interval)
{
	struct v4l2_streamparm param = { .parm.capture.timeperframe = interval->interval };

	return csi_s_param(subdev, &param);
}

static const struct v4l2_subdev_pad_ops pad_ops''')
S='fimc-is-device-sensor.c'
for d in 'module','csi','flite': sub(S,'v4l2_subdev_call(subdev_%s, video, s_mbus_fmt, &subdev_format)'%d,'j3is_s_mbus_fmt(subdev_%s, &subdev_format)'%d)
sub(S,'v4l2_subdev_call(subdev_csi, video, s_parm, param)','j3is_s_timeperframe(subdev_csi, &param->parm.capture.timeperframe)')
sub(S,'''		ret = v4l2_subdev_call(subdev_module, video, s_parm, param);
		if (ret) {''','''		ret = j3is_s_timeperframe(subdev_module, &param->parm.capture.timeperframe);
		/* the module drivers have no such operation */
		if (ret && ret != -ENOIOCTLCMD) {''')
# timers
sub(S,'static void fimc_is_sensor_dtp(unsigned long data)','static void fimc_is_sensor_dtp(struct timer_list *t)')
sub(S,'struct fimc_is_device_sensor *device = (struct fimc_is_device_sensor *)data;\n	struct fimc_is_framemgr *framemgr;\n	struct fimc_is_frame *frame;\n	unsigned long flags;\n	u32 i;\n\n	BUG_ON(!device);\n\n	if (!device->force_stop','struct fimc_is_device_sensor *device = from_timer(device, t, dtp_timer);\n	struct fimc_is_framemgr *framemgr;\n	struct fimc_is_frame *frame;\n	unsigned long flags;\n	u32 i;\n\n	if (!device->force_stop')
sub(S,'setup_timer(&device->dtp_timer, fimc_is_sensor_dtp, (unsigned long)device)','timer_setup(&device->dtp_timer, fimc_is_sensor_dtp, 0)')
I='interface/fimc-is-interface-ischain.c'
sub(I,'static void interface_timer(unsigned long data)','static void interface_timer(struct timer_list *t)')
sub(I,'struct fimc_is_interface *itf = (struct fimc_is_interface *)data;\n	struct fimc_is_core *core;\n	struct fimc_is_device_ischain *device;\n	struct fimc_is_device_sensor','struct fimc_is_interface *itf = from_timer(itf, t, timer);\n	struct fimc_is_core *core;\n	struct fimc_is_device_ischain *device;\n	struct fimc_is_device_sensor')
sub(I,'	init_timer(&this->timer);\n','	timer_setup(&this->timer, interface_timer, 0);\n')
sub(I,'	this->timer.data = (unsigned long)this;\n	this->timer.function = interface_timer;\n','')
H='hardware/fimc-is-hw-control.c'
sub(H,'fimc_is_hardware_shot_timer(unsigned long data)\n{\n	struct fimc_is_hw_ip *hw_ip = (struct fimc_is_hw_ip *)data;\n\n	BUG_ON(!hw_ip);\n','fimc_is_hardware_shot_timer(struct timer_list *t)\n{\n	struct fimc_is_hw_ip *hw_ip = from_timer(hw_ip, t, shot_timer);\n')
sub(H,'setup_timer(&hw_ip->shot_timer, fimc_is_hardware_shot_timer, (unsigned long)hw_ip)','timer_setup(&hw_ip->shot_timer, fimc_is_hardware_shot_timer, 0)',2)
P='sensor/module_framework/fimc-is-device-sensor-peri.c'
rx(P,r'void fimc_is_sensor_flash_expire_handler\(unsigned long data\)\n\{.*?\n\}\n','''void fimc_is_sensor_flash_expire_handler(struct timer_list *t)
{
	struct fimc_is_flash_data *flash_data = from_timer(flash_data, t, flash_expire_timer);

	schedule_work(&flash_data->flash_expire_work);
}
''')
sub(P.replace('.c','.h'),'fimc_is_sensor_flash_expire_handler(unsigned long data)','fimc_is_sensor_flash_expire_handler(struct timer_list *t)')
sub(P,'setup_timer(&flash->flash_data.flash_expire_timer, fimc_is_sensor_flash_expire_handler, (unsigned long)device)','timer_setup(&flash->flash_data.flash_expire_timer, fimc_is_sensor_flash_expire_handler, 0)')
rx(P,r'void fimc_is_sensor_peri_actuator_check_landing_time\(ulong data\)\n\{.*?\n\}\n','''static void fimc_is_sensor_peri_actuator_check_landing_time(struct timer_list *t)
{
	struct fimc_is_actuator_data *actuator_data = from_timer(actuator_data, t, timer_wait);

	warn("Actuator softlanding move is time overrun. Skip by force.\\\\n");
	actuator_data->check_time_out = true;
}
''')
rx(P,r'setup_timer\(&actuator_data->timer_wait,\s*fimc_is_sensor_peri_actuator_check_landing_time,\s*\(ulong\)&actuator_data->check_time_out\)','timer_setup(&actuator_data->timer_wait, fimc_is_sensor_peri_actuator_check_landing_time, 0)')
L='interface/fimc-is-interface-library.c'
sub(L,'int fimc_is_timer_create(void **timer, ulong expires,','''struct fimc_is_lib_timer {
	struct timer_list	timer;	/* first: the library only passes the pointer back */
	void			(*func)(ulong);
	ulong			data;
};

static void fimc_is_lib_timer_fn(struct timer_list *t)
{
	struct fimc_is_lib_timer *lib_timer = from_timer(lib_timer, t, timer);

	lib_timer->func(lib_timer->data);
}

int fimc_is_timer_create(void **timer, ulong expires,''')
sub(L,'''	struct timer_list *pTimer = NULL;
	if (*timer == NULL)
		*timer = kzalloc(sizeof(struct timer_list), GFP_KERNEL);

	pTimer = *timer;

	init_timer(pTimer);
	pTimer->expires = jiffies + expires;
	pTimer->data = (ulong)data;
	pTimer->function = func;
''','''	struct fimc_is_lib_timer *pTimer;

	if (*timer == NULL)
		*timer = kzalloc(sizeof(*pTimer), GFP_KERNEL);

	pTimer = *timer;
	if (!pTimer)
		return -ENOMEM;

	timer_setup(&pTimer->timer, fimc_is_lib_timer_fn, 0);
	pTimer->timer.expires = jiffies + expires;
	pTimer->data = data;
	pTimer->func = func;
''')
sub(L,'(ulong)*timer, sizeof(struct timer_list)','(ulong)*timer, sizeof(struct fimc_is_lib_timer)')
sub(L,'							&lib->task_taaisp[i].worker,\n							name);','							&lib->task_taaisp[i].worker,\n							"%s", name);')
sub(L.replace('.c','.h'),'	pgprot_t state;','	pteval_t state;')
sub('fimc-is-device-ischain.c','do_posix_clock_monotonic_gettime(','ktime_get_ts(')
sub('fimc-is-video-3aa.c','ctrls->ctrl_class','V4L2_CTRL_ID2WHICH(ctrls->which)',2)
sub('fimc-is-video.c','	buf->flags &= ~V4L2_BUF_FLAG_USE_SYNC;\n','')
sub('fimc-is-video.c','		if (ctrl->value)\n			panic("intentional panic from camera HAL");\n','')
s0=rd('fimc-is-video-ssvc2.c'); k=s0.index('	vb = queue_vb_FIXME;\n'); cache['fimc-is-video-ssvc2.c']=s0[:k]+s0[k:k+500].replace('	vb = queue_vb_FIXME;\n','').replace('vb->index','buf->index')+s0[k+500:]
sub('fimc-is-video-ssvc2.c','\tstruct vb2_buffer *vb;\n','')
rx('include/fimc-is-module.h',r'#include "\.\./sensor/module/[^\n]*\n','',None)
s0=rd('fimc-is-i2c.c'); k=s0.index('#include '); cache['fimc-is-i2c.c']=s0[:k]+'#include <linux/pinctrl/consumer.h>\n'+s0[k:]
sub('fimc-is-resourcemgr.c','#include <trace/events/exynos.h>\n','')
C='ischain/setup-fimc-is.c'; sub(C,'clk->enable_count','__clk_get_enable_count(clk)',rd(C).count('clk->enable_count'))
if 'clk-provider.h' not in rd(C): rx(C,r'^#include <linux/clk\.h>\n','#include <linux/clk.h>\n#include <linux/clk-provider.h>\n')
sub('fimc-is-groupmgr.c','&gtask->worker, name)','&gtask->worker, "%s", name)')
# files opened by the driver
D='vendor/mcd/fimc-is-sec-define.c'
rx(D,r'ssize_t write_data_to_file\(.*?\n\}\n\nssize_t read_data_from_file\(.*?\n\}\n\nbool fimc_is_sec_file_exist\(.*?\n\}\n','''ssize_t write_data_to_file(char *name, char *buf, size_t count, loff_t *pos)
{
	struct file *fp;
	ssize_t tx;

	fp = filp_open(name, O_WRONLY | O_CREAT | O_TRUNC | O_SYNC, 0660);
	if (IS_ERR(fp)) {
		err("open file error: %s (%ld)", name, PTR_ERR(fp));
		return -EINVAL;
	}

	tx = kernel_write(fp, buf, count, pos);
	if (tx != count) {
		err("fail to write %s. ret %zd", name, tx);
		tx = -ENOENT;
	}
	vfs_fsync(fp, 0);
	filp_close(fp, NULL);

	return tx;
}

ssize_t read_data_from_file(char *name, char *buf, size_t count, loff_t *pos)
{
	struct file *fp;
	ssize_t rx;

	fp = filp_open(name, O_RDONLY, 0);
	if (IS_ERR(fp)) {
		info("%s: cannot open %s (%ld)\\\\n", __func__, name, PTR_ERR(fp));
		return -EINVAL;
	}
	rx = kernel_read(fp, buf, count, pos);
	filp_close(fp, NULL);

	return rx < 0 ? rx : count;
}

bool fimc_is_sec_file_exist(char *name)
{
	struct file *fp = filp_open(name, O_RDONLY, 0);

	if (IS_ERR(fp)) {
		info("%s: %s (%ld)\\\\n", __func__, name, PTR_ERR(fp));
		return false;
	}
	filp_close(fp, NULL);
	return true;
}
''')
V='vendor/mcd/fimc-is-vender.c'
rx(V,r'void fimc_is_sec_copy_err_cnt_to_file\(void\)\n\{.*?\n\}\n','''void fimc_is_sec_copy_err_cnt_to_file(void)
{
	/* error statistics for the vendor's servers: kept in memory only */
	need_update_to_file = false;
}
''')
rx(V,r'void fimc_is_sec_copy_err_cnt_from_file\(void\)\n\{.*?\n\}\n','void fimc_is_sec_copy_err_cnt_from_file(void)\n{\n}\n')
sub('fimc-is-video-sensor.c','#ifdef CONFIG_LEDS_KTD2692\n','#if defined(CONFIG_LEDS_KTD2692) && defined(CONFIG_LEDS_SUPPORT_FRONT_FLASH)\n',2)
# no panics, no memory reserved at boot
F='include/fimc-is-common-config.h'
for d in 'ENABLE_FAULT_HANDLER','ENABLE_PANIC_HANDLER','ENABLE_RESERVED_MEM','FW_PANIC_ENABLE','OVERFLOW_PANIC_ENABLE': sub(F,'\n#define %s\n'%d,'\n/* #define %s */\n'%d)
sub('fimc-is-i2c.c','	if (!core)\n		panic("core is NULL");\n','	if (!core)\n		return -EPROBE_DEFER;\n')
B='include/fimc-is-binary.h'
sub(B,'#define LIB_OFFSET		(VMALLOC_START + 0xF6000000)','/* the library is linked for this address (VMALLOC_START of the 3.18 kernel was 0xffffff8000000000) */\n#define LIB_OFFSET		(0xffffff80F6000000UL)')
K='fimc-is-core.c'
rx(K,r'static struct vm_struct fimc_is_lib_vm;\n.*?(#ifdef CONFIG_CPU_THERMAL_IPA\n)',r'\1')
rx(K,r'	ret = fimc_is_lib_mem_map\(\);\n	if \(ret\) \{.*?\n	\}\n\n','')
M='fimc-is-resourcemgr.c'
rx(M,r'#if !defined\(ENABLE_IS_CORE\) && !defined\(DISABLE_LIB\)\n		ret = fimc_is_load_bin\(\);','''#if !defined(ENABLE_IS_CORE) && !defined(DISABLE_LIB)
		ret = j3is_lib_mem_get();
		if (ret)
			goto p_err;

		ret = fimc_is_load_bin();''')
sub(M,'''p_err:
	info("[RSC] rsctype : %d, rsccount : %d\\n", rsc_type, rsccount + 1);''','''p_err:
	if (ret && resource && core->pdev && !atomic_read(&core->rsccount)) {
		fimc_is_flush_ddk_thread();
		j3is_lib_mem_put();
		pm_relax(&core->pdev->dev);
	}
	info("[RSC] rsctype : %d, rsccount : %d\\n", rsc_type, rsccount + 1);''')
sub(M,'''		pm_relax(&core->pdev->dev);

		clear_bit(FIMC_IS_RM_POWER_ON''','''		/* stops the library threads, then its memory can go; it is loaded again at the next open */
		fimc_is_flush_ddk_thread();
		j3is_lib_mem_put();

		pm_relax(&core->pdev->dev);

		clear_bit(FIMC_IS_RM_POWER_ON''')
s=rd(M); i=s.rindex('static int fimc_is_resourcemgr_deinitmem('); j=s.index('\n}\n',i)
cache[M]=s[:i]+'''static int fimc_is_resourcemgr_deinitmem(struct fimc_is_resourcemgr *resourcemgr)
{
	struct fimc_is_minfo *minfo = &resourcemgr->minfo;
	struct fimc_is_priv_buf **bufs[] = {
		&minfo->pb_setfile, &minfo->pb_rear_cal, &minfo->pb_front_cal, &minfo->pb_debug,
		&minfo->pb_dregion, &minfo->pb_pregion, &minfo->pb_fshared, &minfo->pb_lib,
		&minfo->pb_taaisp, &minfo->pb_lhfd, &minfo->pb_vra, &minfo->pb_tpu,
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(bufs); i++) {
		CALL_VOID_BUFOP(*bufs[i], free, *bufs[i]);
		*bufs[i] = NULL;
	}

	return 0;'''+s[j:]
# declare before the init function, which now cleans up after a partial failure
s=cache[M]; i=s.rindex('static int fimc_is_resourcemgr_initmem('); s=s[:i]+'static int fimc_is_resourcemgr_deinitmem(struct fimc_is_resourcemgr *resourcemgr);\n'+s[i:]
s=s.replace('err("Couldn\'t alloc for FIMC-IS\\n");\n','err("Couldn\'t alloc for FIMC-IS\\n");\n		fimc_is_resourcemgr_deinitmem(resourcemgr);\n'); cache[M]=s
if s.count('fimc_is_resourcemgr_deinitmem(resourcemgr);')<2: print('MISS deinit'); bad+=1
W='ischain/fimc-is-v3_20_0/fimc-is-hw-pwr.c'
sub(W,'		exynos_pmu_read(PMU_ISP_REG_OFFSET + 0x4, &state);\n','		state = readl(pmu + PMU_ISP_REG_OFFSET + 0x4);\n')
sub(W,'	unsigned int state;\n','	unsigned int state;\n	static void __iomem *pmu;\n\n	/* exynos_pmu_read() has no register map on this kernel */\n	if (!pmu)\n		pmu = ioremap(0x11C80000, SZ_64K);\n	if (!pmu)\n		return -ENOMEM;\n')
sub(W,'	int ret = 0;\n#ifdef CONFIG_PM_RUNTIME\n	u32 timeout;','	int ret = 0;\n#ifdef CONFIG_PM_RUNTIME\n	u32 timeout;')
# registrations only with j3_camera=1
off='	if (!j3_camera_enabled)\n		return 0;\n\n'
for f,fn in ((K,'fimc_is_init'),(S,'fimc_is_sensor_init'),('fimc-is-device-preprocessor.c','fimc_is_preproc_init')):
    sub(f,'static int __init %s(void)\n{\n	int ret = platform_driver_register('%fn,'static int __init %s(void)\n{\n	int ret;\n\n%s	ret = platform_driver_register('%(fn,off))
rx('vendor/mcd/fimc-is-device-eeprom.c',r'(static int __init sensor_eeprom_load\(void\)\n\{\n)',lambda m:m.group(1)+off)
# querycap: 4.19 wants the capabilities per node, the stock functions were empty or incomplete
for f in sorted(os.listdir(R)):
    if f.startswith('fimc-is-video-') and f.endswith('.c') and '_querycap(struct file' in rd(f):
        rx(f,r'(static int \w+_querycap\(struct file \*file, void \*\w+,\s*struct v4l2_capability \*cap\)\n\{\n).*?\n\}\n',lambda m:m.group(1)+'	return fimc_is_video_querycap(file, cap);\n}\n')
s0=rd('fimc-is-video.c'); k=s0.index('int fimc_is_video_open('); k=s0.rindex('\n\n',0,k)+2
cache['fimc-is-video.c']=s0[:k]+"""int fimc_is_video_querycap(struct file *file, struct v4l2_capability *cap)
{
	struct video_device *vdev = video_devdata(file);

	strlcpy(cap->driver, "exynos-fimc-is", sizeof(cap->driver));
	strlcpy(cap->card, vdev->name, sizeof(cap->card));
	strlcpy(cap->bus_info, "platform:exynos-fimc-is", sizeof(cap->bus_info));
	cap->device_caps = V4L2_CAP_STREAMING;
	cap->device_caps |= vdev->vfl_dir == VFL_DIR_TX ? V4L2_CAP_VIDEO_OUTPUT_MPLANE : V4L2_CAP_VIDEO_CAPTURE_MPLANE;
	cap->capabilities = cap->device_caps | V4L2_CAP_DEVICE_CAPS;
	return 0;
}

"""+s0[k:]
s0=rd('fimc-is-video.h'); k=s0.index('int fimc_is_video_open('); cache['fimc-is-video.h']=s0[:k]+'int fimc_is_video_querycap(struct file *file, struct v4l2_capability *cap);\n'+s0[k:]
if bad: sys.exit('%d problems, nothing written'%bad)
for f,s in cache.items(): open(R+f,'w',encoding='utf-8',errors='surrogateescape').write(s)
print('written',len(cache))
