// Stand-in for libvndsecril-client: no modem in this image (rild is off), so call-audio requests succeed and do nothing.
#include <secril-client.h>
#include <stdlib.h>
#include <processgroup/sched_policy.h>
extern "C" {
HRilClient OpenClient_RILD(void) { return (HRilClient)calloc(1, sizeof(struct RilClient)); }
int CloseClient_RILD(HRilClient c) { free(c); return RIL_CLIENT_ERR_SUCCESS; }
int Connect_RILD(HRilClient) { return RIL_CLIENT_ERR_SUCCESS; }
int isConnected_RILD(HRilClient) { return 1; }
int Disconnect_RILD(HRilClient) { return RIL_CLIENT_ERR_SUCCESS; }
int RegisterUnsolicitedHandler(HRilClient, uint32_t, RilOnUnsolicited) { return RIL_CLIENT_ERR_SUCCESS; }
int SetCallVolume(HRilClient, SoundType, int) { return 0; }
int SetCallAudioPath(HRilClient, AudioPath) { return 0; }
int SetCallClockSync(HRilClient, SoundClockCondition) { return 0; }
int SetMute(HRilClient, MuteCondition) { return 0; }
int SetTwoMicControl(HRilClient, TwoMicSolDevice, TwoMicSolReport) { return 0; }
// libprocessgroup is not in this vendor; the HAL only uses this to raise its thread's scheduling group
int set_sched_policy(pid_t, SchedPolicy) { return 0; }
}
