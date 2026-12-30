// Minimal 64-bit host for the HIDL audio 7.0 passthrough libraries (LOS 24's own service is 32-bit).
#include <signal.h>
#include <hidl/HidlTransportSupport.h>
#include <hidl/LegacySupport.h>
using namespace android::hardware;
int main() {
    signal(SIGPIPE, SIG_IGN);
    configureRpcThreadpool(16, true /* callerWillJoin */);
    if (registerPassthroughServiceImplementation("android.hardware.audio@7.0::IDevicesFactory", "default") != android::OK) return 1;
    if (registerPassthroughServiceImplementation("android.hardware.audio.effect@7.0::IEffectsFactory", "default") != android::OK) return 2;
    joinRpcThreadpool();
}
