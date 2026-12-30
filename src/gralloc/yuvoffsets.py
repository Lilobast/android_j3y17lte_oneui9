#!/usr/bin/env python3
# yuvoffsets.py <copy of mapper.cpp>: lock_ycbcr with usage 0 answers with offsets (planes counted from address 0), as Mesa's u_gralloc_fallback expects.
# The allocator gave real addresses; Mesa used their low 32 bits as offsets and the GPU read far outside the picture ("Unhandled Page fault ... READ"), then
# the whole screen froze: every video frame drawn by the GPU (gallery, 2026-12-25), also the NV21 camera preview before. Other locks are unchanged.
import re,sys
p=sys.argv[1]; s=open(p).read()
if 'j3_layout_only' in s: print('offset fix already in the source'); sys.exit()
i=s.index('int gralloc_lock_ycbcr('); j=s.index('\n}\n',i); f=s[i:j]
a='''    if (!hnd->base)
        gralloc_map(module, hnd);

    // If all CPU addresses are still NULL, do not anything.
    if (!hnd->base && !hnd->base1 && !hnd->base2)
        return 0;
'''; assert f.count(a)==1
h,t=f.split(a); assert 'hnd->base' not in h; t,n=re.subn(r'hnd->base([12]?)\b',r'j3_base\1',t); assert n==t.count('j3_base')>30
f=h+'''    /* usage 0: only the layout is wanted, as offsets inside each buffer; no CPU mapping needed */
    const bool j3_layout_only = usage == 0;
    if (!j3_layout_only) {
        if (!hnd->base)
            gralloc_map(module, hnd);

        // If all CPU addresses are still NULL, do not anything.
        if (!hnd->base && !hnd->base1 && !hnd->base2)
            return 0;
    }
    const uint64_t j3_base = j3_layout_only ? 0 : hnd->base;
    const uint64_t j3_base1 = j3_layout_only ? 0 : hnd->base1;
    const uint64_t j3_base2 = j3_layout_only ? 0 : hnd->base2;
'''+t
open(p,'w').write(s[:i]+f+s[j:])
