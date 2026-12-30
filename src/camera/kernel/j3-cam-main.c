// SPDX-License-Identifier: GPL-2.0
/*
 * Switch of the fimc-is2 port: without j3_camera=1 on the kernel command line no driver of this folder is registered,
 * and the camera nodes of the device tree (marked "j3,camera", status "disabled") stay disabled, so no power domain,
 * clock, regulator, pin or i2c controller of the camera is touched.
 */
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/string.h>

bool j3_camera_enabled __ro_after_init;

static int __init j3_camera_setup(char *str)
{
	if (str && kstrtobool(str, &j3_camera_enabled))
		pr_warn("j3_camera: bad value %s\n", str);
	return 0;
}
early_param("j3_camera", j3_camera_setup);

static int __init j3_camera_enable_nodes(void)
{
	struct device_node *np;
	int n = 0;

	if (!j3_camera_enabled)
		return 0;

	for_each_node_with_property(np, "j3,camera") {
		struct property *prop = kzalloc(sizeof(*prop), GFP_KERNEL);

		if (!prop)
			return -ENOMEM;
		prop->name = kstrdup("status", GFP_KERNEL);
		prop->value = kstrdup("okay", GFP_KERNEL);
		prop->length = sizeof("okay");
		if (!prop->name || !prop->value || of_update_property(np, prop))
			pr_err("j3_camera: cannot enable %pOF\n", np);
		else
			n++;
	}
	pr_info("j3_camera: on, %d device tree nodes enabled\n", n);
	return 0;
}
/* before the power domains (core/postcore) and of_platform_populate (arch_initcall_sync) */
core_initcall(j3_camera_enable_nodes);
