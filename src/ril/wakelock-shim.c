// 32-bit stand-in for Android 11's libhardware_legacy.so inside the private RIL library folder:
// the only calls the stock rild/libsec-ril use are the two wake lock ones (sysfs instead of the removed HIDL suspend service).
#include <stddef.h>
// bionic, declared by hand (built without its headers)
int open(const char*, int, ...);
int close(int);
int write(int, const void*, size_t);
size_t strlen(const char*);
#define O_WRONLY 1
#define O_CLOEXEC 02000000
extern volatile int* __errno(void);
#define errno (*__errno())
static int put(const char* path, const char* id) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -errno;
    int r = write(fd, id, strlen(id));
    int e = errno;
    close(fd);
    return r < 0 ? -e : 0;
}
int acquire_wake_lock(int lock, const char* id) { (void)lock; return put("/sys/power/wake_lock", id); }
int release_wake_lock(const char* id) { return put("/sys/power/wake_unlock", id); }
