# sound-resync.py <audio_hw.c>: when the player was late, the chip has played on (silence) and everything written after that would land in the past:
# no sound until the player has caught up (up to 7 s measured, 2026-12-26). Go straight to "now" plus two periods instead.
import sys
p = sys.argv[1]; s = open(p).read()
a = "                pcm_device->status = pcm_write(pcm_device->pcm, (void *)buffer, bytes);\n"
b = "static ssize_t out_write(struct audio_stream_out *stream, const void *buffer,\n"
if s.count('static void j3_resync(') == 1 and s.count('j3_resync(pcm_device->pcm, out->config.period_size);\n' + a) == 1: print('sound: catches up at once (already in the source)'); sys.exit()
assert s.count(a) == 1 and s.count(b) == 1 and 'j3_resync' not in s
s = s.replace(a, "                j3_resync(pcm_device->pcm, out->config.period_size);\n" + a)
s = s.replace(b, '''#include <sys/ioctl.h>
#include <sound/asound.h>
static void j3_resync(struct pcm *pcm, unsigned int period)
{
    int fd = pcm_get_poll_fd(pcm);
    snd_pcm_sframes_t delay = 0;
    snd_pcm_uframes_t skip;

    if (fd < 0 || ioctl(fd, SNDRV_PCM_IOCTL_DELAY, &delay) != 0 || delay >= 0)
        return;
    skip = (snd_pcm_uframes_t)(-delay) + 2 * period;
    if (ioctl(fd, SNDRV_PCM_IOCTL_FORWARD, &skip) < 0)
        ALOGW("late by %ld frames, skip failed", (long)-delay);
    else
        ALOGI("late by %ld frames, skipped", (long)-delay);
}

''' + b)
open(p, 'w').write(s); print('sound: catches up at once after a late buffer')
