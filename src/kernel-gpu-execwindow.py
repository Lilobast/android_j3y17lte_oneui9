# J3 exec window: shader programs in one 16 MB block. usage: kfix.py <panfrost_gem.c>
import sys
p=sys.argv[1]; s=open(p,newline='').read()
if 'J3 exec window' in s: print('already'); sys.exit()
a='''	ret = drm_mm_insert_node_generic(&priv->mm, &mapping->mmnode,
					 size >> PAGE_SHIFT, align, color, 0);
'''
assert s.count(a)==1
b='''	/*
	 * J3 exec window: a fragment shader jumps to its blend shader with a
	 * 24-bit program counter, so both must sit in the same 16MB block or
	 * the job dies with INSTR_INVALID_PC. Keep all executable buffers in
	 * the first block of the address space (32..48MB) and the rest out.
	 */
	if (!bo->noexec)
		ret = drm_mm_insert_node_in_range(&priv->mm, &mapping->mmnode,
						  size >> PAGE_SHIFT, align, color,
						  SZ_32M >> PAGE_SHIFT,
						  (SZ_32M + SZ_16M) >> PAGE_SHIFT,
						  DRM_MM_INSERT_BEST);
	else
		ret = drm_mm_insert_node_in_range(&priv->mm, &mapping->mmnode,
						  size >> PAGE_SHIFT, align, color,
						  (SZ_32M + SZ_16M) >> PAGE_SHIFT,
						  SZ_4G >> PAGE_SHIFT,
						  DRM_MM_INSERT_BEST);
	if (ret)
		ret = drm_mm_insert_node_generic(&priv->mm, &mapping->mmnode,
						 size >> PAGE_SHIFT, align, color, 0);
'''
open(p,'w',newline='').write(s.replace(a,b)); print('patched')
