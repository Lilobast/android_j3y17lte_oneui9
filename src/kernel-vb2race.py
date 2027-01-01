# kernel-vb2race.py <kernel tree>: camera crash "list_add double add" in vb2_buffer_done (1 January 2027, camera closed under load).
# Two callers (stream off and the camera's own thread) both saw the buffer as active and both put it on the done list. Decide under the lock.
import sys
p=sys.argv[1]+'/drivers/media/common/videobuf2/videobuf2-core.c'; s=open(p).read()
a='''	spin_lock_irqsave(&q->done_lock, flags);
	if (vb->state == VB2_BUF_STATE_ACTIVE)
		atomic_dec(&q->owned_by_drv_count);
'''
assert s.count(a)==1
s=s.replace(a,'''	spin_lock_irqsave(&q->done_lock, flags);
	/* stream off and the driver's thread can both get here for one buffer */
	dup = vb->state != VB2_BUF_STATE_ACTIVE &&
	      vb->state != VB2_BUF_STATE_ERROR;
	if (!dup && vb->state == VB2_BUF_STATE_ERROR)
		list_for_each_entry(b, &q->done_list, done_entry)
			if (b == vb) {
				dup = true;
				break;
			}
	if (dup) {
		spin_unlock_irqrestore(&q->done_lock, flags);
		pr_warn_ratelimited("vb2: buffer %d was already done\\n", vb->index);
		return;
	}
	if (vb->state == VB2_BUF_STATE_ACTIVE)
		atomic_dec(&q->owned_by_drv_count);
''')
i=s.index('static void vb2_process_buffer_done(struct'); b='	unsigned int plane;\n'; j=s.index(b,i)
s=s[:j]+b+'	struct vb2_buffer *b;\n	bool dup;\n'+s[j+len(b):]
open(p,'w').write(s)
