// o9nohal: Samsung security HALs this phone doesn't have (engineering mode, VaultKeeper, real time token).
// One UI asks for them with getService(), which sleeps 5 s per request when the name is missing, on system_server's main thread too.
// This program registers the names and refuses every request (STATUS_UNKNOWN_TRANSACTION): callers see "not available" at once.
// Not declared in the vendor manifest on purpose (isDeclared() stays false, so nothing new starts relying on them).
// It never reports success, a token, a mode or a lock state.
// It also listens on the socket of Samsung's factory test daemon (/data/misc/.socket_stream), which this phone lacks: SatsService in system_server tries
// to connect every 5 s for ever. Connected, it waits quietly for a command; none is ever sent, and what it writes is thrown away.
#include <android/binder_ibinder.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
static const char* gSock = "/data/misc/.socket_stream";
static void* sats(void* a) {
    (void)a; struct sockaddr_un u; memset(&u, 0, sizeof u); u.sun_family = AF_UNIX; strcpy(u.sun_path, gSock);
    int s = -1;
    for (int i = 0; i < 60; i++, sleep(2)) { // /data may not be there yet
        s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (s < 0) return NULL;
        unlink(gSock); if (!bind(s, (struct sockaddr*)&u, sizeof u)) { chmod(gSock, 0660); if (!listen(s, 4)) break; }
        close(s); s = -1;
    }
    while (s >= 0) { int c = accept4(s, NULL, NULL, SOCK_CLOEXEC); if (c < 0) { sleep(5); continue; } char b[256]; while (read(c, b, sizeof b) > 0) {} close(c); }
    return NULL;
}
static void* cr(void* a) { return a; }
static void de(void* a) { (void)a; }
static binder_status_t tr(AIBinder* b, transaction_code_t c, const AParcel* i, AParcel* o) { (void)b; (void)c; (void)i; (void)o; return STATUS_UNKNOWN_TRANSACTION; }
int main(int argc, char** argv) {
    if (argc > 2 && !strcmp(argv[1], "socket")) { gSock = argv[2]; sats(NULL); return 1; } // for the test on the PC side
    pthread_t t; pthread_create(&t, NULL, sats, NULL);
    static const char* n[] = { "vendor.samsung.hardware.security.engmode.ISehEngmode", "vendor.samsung.hardware.security.vaultkeeper.ISehVaultKeeper",
                               "vendor.samsung.hardware.security.rtts.ISehRealTimeToken" };
    int k = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    for (unsigned i = 0; i < sizeof n / sizeof *n; i++) {
        char s[128]; AIBinder_Class* c = AIBinder_Class_define(n[i], cr, de, tr);
        AIBinder* b = AIBinder_new(c, NULL);
        snprintf(s, sizeof s, "%s/default", n[i]);
        int r = AServiceManager_addService(b, s);
        if (k >= 0) dprintf(k, "oneui9: nohal %s: %d\n", n[i], r);
    }
    ABinderProcess_joinThreadPool();
    return 1;
}
