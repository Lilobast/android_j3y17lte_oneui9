#!/usr/bin/env python3
"""s2-dtb.py <dt in> <dt out> [mem|all]: LineageOS 24's device tree (pf80 and later) for One UI 9.
Switched off (status = "disabled"): the hardware watchdog (Samsung's init would find it as /dev/watchdog0, softdog would become /dev/watchdog1, and init arms that one with 100 s
during the start: a slow first start could end in a restart loop), and the modem and GPS interfaces, which this image doesn't use. With "mem" the modem's 92 MB can go to Android
(drivers/soc/samsung/j3-modemram.c). Everything else stays byte for byte."""
import os, re, subprocess, sys, tempfile
OFF = ['watchdog@10170000', 'mif_pdata', 'shmem@90000000', 'mcu_ipc@10500000', 'mcu_ipc@10570000', 'gnss_pdata']
if 'all' in sys.argv[3:]: OFF = OFF[:1]  # kernel with modem, camera and GPS: only the watchdog stays off
if 'wdt' in sys.argv[3:]: OFF = [x for x in OFF if x[:4] != 'watc']  # only for kernels without CONFIG_SOFT_WATCHDOG: then the hardware watchdog is the only one, and nothing arms it by itself
assert OFF or 'all' in sys.argv[3:]
H = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../los24/scripts/tools/dtbh.py'); D = os.path.expanduser('~/oneui9/eout/scripts/dtc/dtc')
run = lambda *a: subprocess.run(a, check=True, capture_output=True).stdout
with tempfile.TemporaryDirectory(dir=os.path.expanduser('~/oneui9/scr')) as t:
    run('python3', '-I', H, 'unpack', sys.argv[1], t + '/d'); p = t + '/d/entry_0.dtb'; old = open(p, 'rb').read()
    s = run(D, '-q', '-I', 'dtb', '-O', 'dts', p).decode()
    def comp(x, o):
        open(t + '/x.dts', 'w').write(x); run(D, '-q', '-I', 'dts', '-O', 'dtb', '-o', o, t + '/x.dts'); return run(D, '-q', '-I', 'dtb', '-O', 'dts', o).decode()
    assert comp(s, t + '/same.dtb') == s, 'device tree does not survive the round trip'
    n = s
    for k in OFF:
        m = re.findall(r'^\t%s \{\n(?:\t\t.*\n)' % re.escape(k), n, re.M); assert len(m) == 1, (k, len(m))
        i = n.index(m[0]); e = n.index('\n\t};', i); x = re.sub(r'\n\t\tstatus = "[^"]*";', '', n[i:e])
        x = x.split('\n', 1); n = n[:i] + x[0] + '\n\t\tstatus = "disabled";\n' + x[1] + n[e:]
    if 'mem' in sys.argv[3:]:
        m = re.search(r'\n\t\tmodem_if@73400000 \{.*?\n\t\t\};', n, re.S); assert m and '0x73400000' in m[0] and '0x5c00000' in m[0].lower(), m and m[0]
        ph = re.search(r'\n\t\t\tphandle = <[^>]*>;', m[0]); r = re.search(r'\n\t\t\treg = <[^>]*>;', m[0])
        n = n.replace(m[0], '\n\t\tmodem_ram@73400000 {\n\t\t\tcompatible = "j3,modem-ram";' + r[0] + (ph[0] if ph else '') + '\n\t\t};')
    new = comp(n, p); a, b = s.splitlines(), new.splitlines()
    import difflib
    for l in difflib.unified_diff(a, b, 'before', 'after', lineterm='', n=0): print(l)
    run('python3', '-I', H, 'pack', t + '/d', sys.argv[2])
    run('python3', '-I', H, 'unpack', sys.argv[2], t + '/c'); assert open(t + '/c/entry_0.dtb', 'rb').read() == open(p, 'rb').read()
