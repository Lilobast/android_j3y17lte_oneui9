#!/usr/bin/env python3
# yuvheap.py <copy of gralloc.cpp>: video and camera pictures (YUV) never go into the 96 MB display pool (vframe_heap). The display (DECON) only shows RGB and
# the composer knows no YUV format, so the GPU always draws them. In the pool they only took space, and with a full pool the allocation failed:
# Samsung's video player then played the sound without the picture ("Background play"). RGB buffers keep the pool and its fallback.
import sys
p=sys.argv[1]; s=open(p).read()
for f in ('static int gralloc_alloc_framework_yuv(','static int gralloc_alloc_yuv('):
    assert s.count(f)==1; i=s.index(f); a='unsigned int heap_mask = _select_heap(usage);'; j=s.index(a,i); assert j-i<700
    s=s[:j]+'unsigned int heap_mask = _select_heap(usage & ~(GRALLOC_USAGE_HW_FB | GRALLOC_USAGE_HW_COMPOSER)); /* J3: YUV is never scanned out */'+s[j+len(a):]
open(p,'w').write(s)
