# kernel-ksu-hooks.py <kernel copy>: the calls KernelSU-Next (branch legacy, syscall table mode) still needs in the kernel itself: program start, read of init.rc,
# reboot() (how its app and service reach it) and the volume key count for its safe mode. Only for the optional KernelSU-Next kernel, never for the normal one.
import sys
r = sys.argv[1] + '/'; assert r.rstrip('/').endswith('/ksu/k'), 'only for the KernelSU copy'
def put(p, decl, before, old, new):
    s = open(r + p).read()
    if 'J3 KernelSU' in s: print(p, 'already done'); return
    assert s.count(old) == 1 and s.count(before) == 1, (p, s.count(old), s.count(before))
    s = s.replace(old, new); s = s.replace(before, '#ifdef CONFIG_KSU /* J3 KernelSU */\n' + decl + '#endif\n' + before); open(r + p, 'w').write(s); print(p, 'ok')
H = '#ifdef CONFIG_KSU\n%s#endif\n'
a = 'static int do_execveat_common(int fd, struct filename *filename,\n'
put('fs/exec.c', 'extern bool ksu_execveat_hook __read_mostly;\nextern int ksu_handle_execveat_ksud(int *fd, struct filename **filename_ptr, void *argv, void *envp, int *flags);\n', a,
    '{\n\treturn __do_execve_file(fd, filename, argv, envp, flags, NULL);\n', '{\n' + H % '\tif (unlikely(ksu_execveat_hook))\n\t\tksu_handle_execveat_ksud(&fd, &filename, &argv, &envp, &flags);\n' + '\treturn __do_execve_file(fd, filename, argv, envp, flags, NULL);\n')
a = 'SYSCALL_DEFINE3(read, unsigned int, fd, char __user *, buf, size_t, count)\n'
put('fs/read_write.c', 'extern bool ksu_init_rc_hook __read_mostly;\nextern void ksu_handle_sys_read(unsigned int fd);\n', a,
    '{\n\treturn ksys_read(fd, buf, count);\n', '{\n' + H % '\tif (unlikely(ksu_init_rc_hook))\n\t\tksu_handle_sys_read(fd);\n' + '\treturn ksys_read(fd, buf, count);\n')
a = 'SYSCALL_DEFINE2(newfstat, unsigned int, fd, struct stat __user *, statbuf)\n'
s = open(r + 'fs/stat.c').read(); b = '\t\terror = cp_new_stat(&stat, statbuf);\n\n\treturn error;\n}\n'; i = s.index(a)
if 'J3 KernelSU' not in s:
    j = s.index(b, i); assert j - i < 260; s = s[:j] + '\t\terror = cp_new_stat(&stat, statbuf);\n' + H % '\tif (!error && unlikely(ksu_init_rc_hook))\n\t\tksu_handle_newfstat_ret(&fd, &statbuf);\n' + '\n\treturn error;\n}\n' + s[j + len(b):]
    s = s.replace(a, '#ifdef CONFIG_KSU /* J3 KernelSU */\nextern bool ksu_init_rc_hook __read_mostly;\nextern void ksu_handle_newfstat_ret(unsigned int *fd, struct stat __user **statbuf_ptr);\n#endif\n' + a); open(r + 'fs/stat.c', 'w').write(s); print('fs/stat.c ok')
a = 'SYSCALL_DEFINE4(reboot, int, magic1, int, magic2, unsigned int, cmd,\n'
put('kernel/reboot.c', 'extern int ksu_handle_sys_reboot(int magic1, int magic2, unsigned int cmd, void __user **arg);\n', a,
    '\tint ret = 0;\n\n\t/* We only trust the superuser with rebooting the system. */\n', '\tint ret = 0;\n\n' + H % '\tksu_handle_sys_reboot(magic1, magic2, cmd, &arg);\n' + '\t/* We only trust the superuser with rebooting the system. */\n')
a = 'static void input_handle_event(struct input_dev *dev,\n'
put('drivers/input/input.c', 'extern bool ksu_input_hook __read_mostly;\nextern int ksu_handle_input_handle_event(unsigned int *type, unsigned int *code, int *value);\n', a,
    '\tint disposition = input_get_disposition(dev, type, code, &value);\n\n', '\tint disposition = input_get_disposition(dev, type, code, &value);\n\n' + H % '\tif (unlikely(ksu_input_hook))\n\t\tksu_handle_input_handle_event(&type, &code, &value);\n')
