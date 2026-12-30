import re,glob,os
os.chdir(os.path.expanduser('~/oneui9/kernel/cam/drivers/media/platform/exynos/fimc-is2'))
n=0
for f in glob.glob('**/*.[ch]',recursive=True):
    if f.startswith(('j3-','fimc-is-mem.')): continue
    s=o=open(f,errors='surrogateescape').read()
    s=s.replace('vb->v4l2_buf.index','vb->index')
    s=s.replace('vb->v4l2_buf.type','vb->type')
    # queue_setup: the format argument is gone, allocators are devices
    s=re.sub(r'(_queue_setup\(struct vb2_queue \*vbq,\n)\s*const struct v4l2_format \*fmt,\n',r'\1',s)
    s=re.sub(r'void \*allocators\[\]\)','struct device *alloc_devs[])',s)
    s=s.replace('allocators);','alloc_devs);').replace('BUG_ON(!allocators)','BUG_ON(!alloc_devs)').replace('allocators[plane] = alloc_ctx','alloc_devs[plane] = alloc_ctx')
    s=s.replace('container_of(buf, struct vb2_buffer, v4l2_buf)','queue_vb_FIXME')
    if s!=o:
        n+=1; open(f,'w',errors='surrogateescape').write(s)
print(n)
