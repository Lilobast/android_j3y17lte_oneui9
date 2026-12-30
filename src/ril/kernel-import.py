#!/usr/bin/env python3
# kernel-import.py: modem interface for the One UI 9 kernel tree ~/oneui9/kernel/ril. The driver is a copy of the LineageOS 24 session's
# drivers/misc/j3_modem (~/los24-kernel/exynos7570-4.19, only read); this script adds:
#  - the switch: nothing registers without j3_modem=1 on the kernel command line; efs_guard marker for j3ril
#  - no panic() when the modem daemon reports a modem crash; the phone stays awake while the modem runs
#    (their own fixes since 08:15: PMU registers mapped directly, mailbox lock ready before its interrupt)
import os, re, shutil, subprocess
H = os.path.expanduser("~/"); N = H + "los24-kernel/exynos7570-4.19/"; T = H + "oneui9/kernel/ril/"; D = T + "drivers/misc/j3_modem/"; X = "arch/arm64/boot/dts/exynos/"
def rd(p): return open(p, encoding="latin-1").read()
def wr(p, s): open(p, "w", encoding="latin-1", newline="\n").write(s)
def ed(f, a, b, c=1):
    s = rd(f); assert s.count(a) == c, (f, s.count(a), a[:70]); wr(f, s.replace(a, b))
subprocess.run(["git", "-C", T, "checkout", "-q", "--", "drivers/misc/Kconfig", "drivers/misc/Makefile", X + "Makefile"], check=True)
for p in ("drivers/misc/j3modem", "drivers/misc/j3_modem"): shutil.rmtree(T + p, ignore_errors=True)
for f in os.listdir(T + X):
    if re.match(r"exynos7570-j3y17lte-(modem\.dtsi|panfrost.*-modem\.dts)$", f): os.remove(T + X + f)
shutil.copytree(N + "drivers/misc/j3_modem", D, ignore=shutil.ignore_patterns("*.o", "*.cmd", ".*"))
G = '#include "j3_modem.h"\n'
for f, d in (("mcu_ipc.c", "mcu_ipc_driver"), ("shm_ipc.c", "shmem_driver"), ("modem_main.c", "modem_driver")):
    ed(D + f, "module_platform_driver(%s);" % d, "j3_modem_platform_driver(%s);" % d)
    s = rd(D + f); i = s.index("#include"); wr(D + f, s[:i] + G + s[i:])
if "before the handler can run" not in rd(D + "mcu_ipc.c"):  # fixed at the source since 08:15
  ed(D + "mcu_ipc.c", "	spin_lock_init(&mcu_dat[id].lock);\n\n	dev_err(&pdev->dev, \"%s: mcu_ipc probe done", "	dev_info(&pdev->dev, \"%s: mcu_ipc probe done")
  ed(D + "mcu_ipc.c", "	mcu_ipc_clear_all_interrupt(id);\n\n	/* set argos", "	/* set argos")
  ed(D + "mcu_ipc.c", "	/* Request IRQ */\n", "	spin_lock_init(&mcu_dat[id].lock);\n	mcu_ipc_clear_all_interrupt(id);\n\n	/* Request IRQ */\n")
assert "j3_cp_pmu_map" in rd(D + "j3_pmu_cp.c")  # mapped directly at the source since 08:16
ed(D + "modem_io_device.c", "		panic(iod->msd->cp_crash_info);\n		return 0;", """		/* J3: stock panics here into Samsung's upload mode. Keep the phone running, switch the modem off. */
		mif_err("%s: modem gave up: %s\\n", iod->name, iod->msd->cp_crash_info);
		mc->phone_state = STATE_OFFLINE;
		if (mc->ops.modem_off)
			mc->ops.modem_off(mc);
		return 0;""")
f = D + "modem_ctrl_ss310ap.c"; s = rd(f); i = s.index("#include"); wr(f, s[:i] + G + s[i:])
ed(f, "	mc->phone_state = STATE_OFFLINE;\n\n	if (init_mailbox_regs(mc))", "	mc->phone_state = STATE_OFFLINE;\n\n	/* our kernel's sleep was only tested with the modem off: no suspend while it runs */\n	j3_modem_stay_awake(true);\n\n	if (init_mailbox_regs(mc))")
ed(f, "	exynos_set_cp_power_onoff(CP_POWER_OFF);\n\n	mif_info(\"---\\n\");", "	exynos_set_cp_power_onoff(CP_POWER_OFF);\n	j3_modem_stay_awake(false);\n\n	mif_info(\"---\\n\");")
wr(D + "j3_modem.h", """/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __J3_MODEM_H__
#define __J3_MODEM_H__
#include <linux/platform_device.h>

/* true only with "j3_modem=1" on the kernel command line */
extern bool j3_modem_enabled;
void j3_modem_stay_awake(bool on);

/* module_platform_driver() that registers nothing when the modem is off: no probe, no interrupt, no register access */
#define j3_modem_platform_driver(drv)				\\
static int __init drv##_j3_init(void)				\\
{								\\
	return j3_modem_enabled ? platform_driver_register(&(drv)) : 0; \\
}								\\
device_initcall(drv##_j3_init)

#endif
""")
wr(D + "j3_modem_gate.c", """// SPDX-License-Identifier: GPL-2.0
/* Switch for the built-in modem: off unless the kernel is started with j3_modem=1. The modem itself starts only through /dev/umts_boot0. */
#include <linux/genhd.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/moduleparam.h>
#include <linux/pm_wakeup.h>
#include "j3_modem.h"

#undef MODULE_PARAM_PREFIX
#define MODULE_PARAM_PREFIX "j3_modem."

bool j3_modem_enabled;
static struct wakeup_source *j3_modem_ws;

static int __init j3_modem_setup(char *s)
{
	return kstrtobool(s, &j3_modem_enabled);
}
early_param("j3_modem", j3_modem_setup);

/* /sys/module/j3_modem/parameters/efs_guard: j3ril refuses to run on a kernel without the block guard for EFS/CPEFS */
static int j3_guard_get(char *b, const struct kernel_param *kp)
{
#ifdef J3_PART_GUARD
	return sprintf(b, "Y\\n");
#else
	return sprintf(b, "N\\n");
#endif
}

static int j3_guard_set(const char *v, const struct kernel_param *kp)
{
	return -EPERM;
}

static const struct kernel_param_ops j3_guard_ops = { .get = j3_guard_get, .set = j3_guard_set };
module_param_cb(efs_guard, &j3_guard_ops, NULL, 0444);

void j3_modem_stay_awake(bool on)
{
	if (!j3_modem_ws)
		return;
	if (on)
		__pm_stay_awake(j3_modem_ws);
	else
		__pm_relax(j3_modem_ws);
}

static int __init j3_modem_init(void)
{
	pr_info("j3-modem: %s\\n", j3_modem_enabled ? "enabled (j3_modem=1)" : "off");
	if (j3_modem_enabled)
		j3_modem_ws = wakeup_source_register(NULL, "j3_modem");
	return 0;
}
subsys_initcall(j3_modem_init);
""")
ed(D + "Makefile", "+= mcu_ipc.o ", "+= j3_modem_gate.o mcu_ipc.o ")
p = T + "drivers/misc/Makefile"; wr(p, rd(p).rstrip("\n") + "\nobj-$(CONFIG_J3_MODEM)		+= j3_modem/\n")
p = T + "drivers/misc/Kconfig"; s = rd(p); k = s.rindex("endmenu"); wr(p, s[:k] + 'source "drivers/misc/j3_modem/Kconfig"\n' + s[k:])
shutil.copy(N + X + "exynos7570-j3y17lte-modem.dtsi", T + X)
wr(T + X + "exynos7570-j3y17lte-panfrost-modem.dts", '// SPDX-License-Identifier: GPL-2.0\n/* pf71 + modem interface; no driver binds to it without j3_modem=1 */\n#include "exynos7570-j3y17lte-panfrost.dts"\n#include "exynos7570-j3y17lte-modem.dtsi"\n')
ed(T + X + "Makefile", "dtb-y += exynos7570-j3y17lte-panfrost.dtb\n", "dtb-y += exynos7570-j3y17lte-panfrost.dtb\ndtb-y += exynos7570-j3y17lte-panfrost-modem.dtb\n")
wr(T + "arch/arm64/configs/j3y17lte_modem.fragment", "# J3: built-in SS310 modem interface; does nothing without j3_modem=1 on the kernel command line\nCONFIG_J3_MODEM=y\n")
print("imported", len(os.listdir(D)), "entries")
