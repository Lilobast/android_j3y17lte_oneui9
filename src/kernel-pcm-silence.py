# kernel-pcm-silence.py <kernel tree>: silence_size UINT_MAX = "always" from 64-bit programs too (pcm_compat.c does it for 32-bit ones).
# tinyalsa's pcm_config has only 32 bits for it. Without this the sound driver could only use 0, and the chip repeated old sound whenever an app was late: crunchy sound (tester, 2026-12-26).
import sys
p=sys.argv[1]+'/sound/core/pcm_native.c'; s=open(p).read(); a='''	if (params->silence_size >= runtime->boundary) {
		if (params->silence_threshold != 0)'''
if 'j3: UINT_MAX' in s: print('already'); sys.exit()
assert s.count(a)==1
open(p,'w').write(s.replace(a,'''	/* j3: UINT_MAX from tinyalsa's 32-bit field means "fill everything played with silence" */
	if (params->silence_size == UINT_MAX)
		params->silence_size = runtime->boundary;
'''+a)); print('patched')
