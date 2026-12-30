# usage: usb-retry.py <kernel tree>. test28 kernel: (1) USB controller failed to start after a cable was plugged in -> off/on again, up to 5 times;
# (2) /sys/module/j3_modem/parameters/stay_awake: Y (default) = no sleep while the modem runs, N = sleep allowed. Safe to run twice.
import sys
T = sys.argv[1] + '/'
def ed(f, a, b, mark):
    p = T + f; s = open(p).read()
    if mark in s: print(f, 'already'); return
    assert s.count(a) == 1, (f, a, s.count(a)); open(p, 'w').write(s.replace(a, b)); print(f, 'changed')
G = 'drivers/usb/dwc3/gadget.c'; s = open(T + G).read()
if 'j3_dwc3_start_err' not in s:
    a = '	if (ret)\n		dev_err(dwc->dev, "dwc3 gadget run/stop error:%d\\n", ret);\n'; assert s.count(a) == 1, s.count(a)
    s = s.replace(a, a + '	j3_dwc3_start_err = is_active ? ret : 0;\n')
    i = s.index(a); f = s.rfind('\nstatic int dwc3_gadget_vbus_session(', 0, i); g = s.rfind('\nint dwc3_gadget_vbus_session(', 0, i); f = max(f, g); assert f > 0 and i - f < 6000, (f, i)
    s = s[:f] + '\n/* J3: result of the last start, read by j3-bringup.c */\nint j3_dwc3_start_err;\n' + s[f:]; open(T + G, 'w').write(s); print(G, 'changed')
B = 'drivers/soc/samsung/j3-bringup.c'
ed(B, 'static void j3_vbus_work_fn(struct work_struct *w)\n{\n	if (!j3_vbus_follow || j3_cable < 0)\n		return;\n	j3_vbus_set(j3_cable == 1);\n}\n',
'''/* The controller sometimes fails to start on attach ("failed to enable ep0out", run/stop -110, seen 2026-12-26): USB then stayed dead until the next replug */
extern int j3_dwc3_start_err;
static int j3_usb_test_err;	/* test: number of starts to treat as failed */
module_param_named(usb_test_err, j3_usb_test_err, int, 0644);
static int j3_usb_retries;	/* retries done since the start of the kernel */
module_param_named(usb_retries, j3_usb_retries, int, 0444);
static int j3_usb_try;
static void j3_usb_check_fn(struct work_struct *w);
static DECLARE_DELAYED_WORK(j3_usb_check, j3_usb_check_fn);

static void j3_usb_check_fn(struct work_struct *w)
{
	int err = j3_dwc3_start_err;

	if (j3_usb_test_err > 0) {
		j3_usb_test_err--;
		err = -1;
	}
	if (!err || !j3_vbus_follow || j3_cable != 1)
		return;
	if (++j3_usb_try > 5) {
		pr_err("j3-bringup: USB start failed %d, giving up\\n", err);
		return;
	}
	j3_usb_retries++;
	pr_warn("j3-bringup: USB start failed %d, retry %d\\n", err, j3_usb_try);
	j3_vbus_set(false);
	msleep(700);
	if (j3_cable == 1)
		j3_vbus_set(true);
	schedule_delayed_work(&j3_usb_check, 2 * HZ);
}

static void j3_vbus_work_fn(struct work_struct *w)
{
	if (!j3_vbus_follow || j3_cable < 0)
		return;
	j3_vbus_set(j3_cable == 1);
	if (j3_cable == 1) {
		j3_usb_try = 0;
		mod_delayed_work(system_wq, &j3_usb_check, 2 * HZ);
	}
}
''', 'j3_usb_check_fn')
M = 'drivers/misc/j3_modem/j3_modem_gate.c'
ed(M, '''	if (!j3_modem_ws)
		return;
	if (on)
		__pm_stay_awake(j3_modem_ws);
	else
		__pm_relax(j3_modem_ws);
}
''', '''	j3_modem_running = on;
	if (!j3_modem_ws)
		return;
	if (on && j3_modem_awake)
		__pm_stay_awake(j3_modem_ws);
	else
		__pm_relax(j3_modem_ws);
}

/* /sys/module/j3_modem/parameters/stay_awake */
static int j3_awake_set(const char *v, const struct kernel_param *kp)
{
	int ret = param_set_bool(v, kp);

	if (!ret)
		j3_modem_stay_awake(j3_modem_running);
	return ret;
}

static const struct kernel_param_ops j3_awake_ops = { .get = param_get_bool, .set = j3_awake_set };
module_param_cb(stay_awake, &j3_awake_ops, &j3_modem_awake, 0644);
''', 'j3_awake_set')
s = open(T + M).read()
if 'j3_modem_running;' not in s:
    s = s.replace('static struct wakeup_source *j3_modem_ws;\n', 'static struct wakeup_source *j3_modem_ws;\nstatic bool j3_modem_running;\nstatic bool j3_modem_awake = true;\n', 1); open(T + M, 'w').write(s)
