// PC test for secril_client64.c: a pretend rild checks the peer's name and every byte
#include <assert.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <secril-client.h>
static volatile int wb = -1; static int on(HRilClient h, const void *d, size_t n) { (void)h; assert(n == 1); wb = *(const int *)d; return 0; }
static void get(int f, int len, const uint8_t *d) { uint8_t b[32]; int32_t v[3]; uint32_t n; assert(read(f, &n, 4) == 4); n = ntohl(n); assert(n == 12u + ((len + 3) & ~3)); assert(read(f, b, n) == (ssize_t)n); memcpy(v, b, 12); assert(v[0] == 59 && v[1] > 0 && v[2] == len && !memcmp(b + 12, d, len)); }
int main(int ac, char **av) {
    (void)ac; (void)av; HRilClient c = OpenClient_RILD(); assert(c && !RegisterUnsolicitedHandler(c, 11001, on));
    assert(!Connect_RILD(c) && !isConnected_RILD(c) && !SetCallVolume(c, 0, 3)); puts("ok without rild: like the stub");
    struct sockaddr_un a = {.sun_family = AF_UNIX}; memcpy(a.sun_path + 1, "VND_Multiclient", 15); int s = socket(AF_UNIX, SOCK_STREAM, 0); assert(!bind(s, (void *)&a, offsetof(struct sockaddr_un, sun_path) + 16) && !listen(s, 2));
    assert(!Connect_RILD(c) && isConnected_RILD(c)); int f = accept(s, 0, 0); assert(f >= 0);
    char p[64], n[128] = {0}; struct ucred u; socklen_t l = sizeof u; assert(!getsockopt(f, SOL_SOCKET, SO_PEERCRED, &u, &l)); snprintf(p, sizeof p, "/proc/%d/cmdline", u.pid); int q = open(p, O_RDONLY); assert(read(q, n, 127) > 0); printf("peer name %s\n", n); assert(!strcmp(n, "/vendor/bin/hw/android.hardware.audio@"));
    assert(!SetCallVolume(c, SOUND_TYPE_SPEAKER, 4)); get(f, 6, (uint8_t[]){8, 3, 0, 6, 0x11, 4}); assert(!SetCallAudioPath(c, SOUND_AUDIO_PATH_SPEAKER)); get(f, 6, (uint8_t[]){8, 5, 0, 6, 6, 0});
    assert(!SetCallClockSync(c, SOUND_CLOCK_START)); get(f, 5, (uint8_t[]){8, 0xa, 0, 5, 1}); assert(!SetMute(c, TX_MUTE)); get(f, 5, (uint8_t[]){8, 0xb, 0, 5, 1}); assert(!SetTwoMicControl(c, FORTEMEDIA, TWO_MIC_SOLUTION_ON)); get(f, 6, (uint8_t[]){8, 0xd, 0, 6, 1, 1});
    uint32_t m[5] = {htonl(16), 1, 11001, 1, 1}; assert(write(f, m, 7) == 7); usleep(50000); assert(write(f, (char *)m + 7, 13) == 13); for (int i = 0; i < 100 && wb < 0; i++) usleep(10000); assert(wb == 1); puts("ok messages and wideband report");
    close(f); for (int i = 0; i < 100 && isConnected_RILD(c); i++) usleep(10000); assert(!isConnected_RILD(c)); assert(!Connect_RILD(c) && isConnected_RILD(c)); f = accept(s, 0, 0); close(f); close(s); usleep(100000);
    assert(!SetMute(c, TX_UNMUTE) && !CloseClient_RILD(c)); puts("ok rild restart and rild gone"); return 0;
}
