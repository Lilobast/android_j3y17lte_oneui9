#!/usr/bin/env python3
"""J3 2017: keep the last freed window pictures (contiguous blocks) for reuse instead of taking a new area out of CMA each time (7-17 ms per picture:
cma_alloc migrates pages and waits for all cores; 43-88 ms at each opening of the shade, quick panel or Recents).
Limits: ion_cma_keep.keep_mb (0 = off, tested with 16: +1 fps, but 3 of 3 camera starts had failed requests, so off), keep_s (60), blocks of at most 4 MB, same size only, never protected memory, always cleared before reuse,
given back when an allocation fails or the system runs out of memory.
usage: kernel-ionkeep.py <kernel tree>"""
import sys
p = sys.argv[1] + '/drivers/staging/android/ion/ion_cma_heap.c'; s = open(p).read()
if 'j3_keep' in s: print('already'); sys.exit()
def rep(a, b):
    global s
    assert s.count(a) == 1, (s.count(a), a); s = s.replace(a, b)
rep('#include <asm/cacheflush.h>\n', '#include <linux/moduleparam.h>\n#include <linux/oom.h>\n#include <linux/workqueue.h>\n\n#include <asm/cacheflush.h>\n')
rep('/* ION CMA heap operations functions */\n', r'''/* J3: freed window pictures wait here for the next window. See oneui9/src/kernel-ionkeep.py */
#undef MODULE_PARAM_PREFIX
#define MODULE_PARAM_PREFIX "ion_cma_keep."
#define J3_KEEP_N	8
#define J3_KEEP_MAX	(SZ_4M >> PAGE_SHIFT)
static struct j3_keep {
	struct cma *cma;
	struct page *pages;
	unsigned long nr;
	unsigned long stamp;
} j3_keep[J3_KEEP_N];
static unsigned long j3_keep_pages;
static DEFINE_SPINLOCK(j3_keep_lock);
static uint keep_mb = 0, keep_s = 60, n_reuse, n_new;
module_param(keep_mb, uint, 0644);
module_param(keep_s, uint, 0644);
module_param(n_reuse, uint, 0444);
module_param(n_new, uint, 0444);
static void j3_keep_fn(struct work_struct *w);
static DECLARE_DEFERRABLE_WORK(j3_keep_work, j3_keep_fn);

/* takes the oldest block that fits the rule out of the list; age 0 = any */
static bool j3_keep_pop(struct j3_keep *o, struct cma *cma, unsigned long nr,
			unsigned long age)
{
	int i, best = -1;

	spin_lock(&j3_keep_lock);
	for (i = 0; i < J3_KEEP_N; i++) {
		struct j3_keep *k = &j3_keep[i];

		if (!k->pages || (cma && k->cma != cma) || (nr && k->nr != nr))
			continue;
		if (age && time_before(jiffies, k->stamp + age))
			continue;
		if (best < 0 || time_before(k->stamp, j3_keep[best].stamp))
			best = i;
	}
	if (best >= 0) {
		*o = j3_keep[best];
		j3_keep[best].pages = NULL;
		j3_keep_pages -= o->nr;
	}
	spin_unlock(&j3_keep_lock);
	return best >= 0;
}

static unsigned long j3_keep_drop(struct cma *cma, unsigned long age)
{
	struct j3_keep o;
	unsigned long n = 0;

	while (j3_keep_pop(&o, cma, 0, age)) {
		cma_release(o.cma, o.pages, o.nr);
		n += o.nr;
	}
	return n;
}

static void j3_keep_fn(struct work_struct *w)
{
	j3_keep_drop(NULL, max(keep_s, 1U) * HZ);
	if (READ_ONCE(j3_keep_pages))
		schedule_delayed_work(&j3_keep_work, 10 * HZ);
}

/* true: the block is kept, the caller must not release it */
static bool j3_keep_put(struct cma *cma, struct page *pages, unsigned long nr)
{
	unsigned long max = min(READ_ONCE(keep_mb), 32U) * (SZ_1M >> PAGE_SHIFT);
	struct j3_keep o;
	bool ok = false;
	int i;

	if (nr > J3_KEEP_MAX || nr > max)
		return false;
	while (READ_ONCE(j3_keep_pages) + nr > max && j3_keep_pop(&o, NULL, 0, 0))
		cma_release(o.cma, o.pages, o.nr);
	spin_lock(&j3_keep_lock);
	for (i = 0; i < J3_KEEP_N && j3_keep_pages + nr <= max; i++) {
		if (j3_keep[i].pages)
			continue;
		j3_keep[i].cma = cma;
		j3_keep[i].pages = pages;
		j3_keep[i].nr = nr;
		j3_keep[i].stamp = jiffies;
		j3_keep_pages += nr;
		ok = true;
		break;
	}
	spin_unlock(&j3_keep_lock);
	if (ok)
		schedule_delayed_work(&j3_keep_work, 10 * HZ);
	return ok;
}

static int j3_keep_oom(struct notifier_block *n, unsigned long v, void *freed)
{
	*(unsigned long *)freed += j3_keep_drop(NULL, 0);
	return NOTIFY_OK;
}
static struct notifier_block j3_keep_oom_nb = { .notifier_call = j3_keep_oom };

static int __init j3_keep_init(void)
{
	return register_oom_notifier(&j3_keep_oom_nb);
}
late_initcall(j3_keep_init);

/* ION CMA heap operations functions */
''')
rep('''	int ret = -ENOMEM;

	pages = cma_alloc(cma_heap->cma, nr_pages, align, false);
	if (!pages) {
''', '''	struct j3_keep kept;
	int ret = -ENOMEM;

	/* protected memory always comes fresh; the alignment is the heap's own, so every kept block has it */
	if (!protected && j3_keep_pop(&kept, cma_heap->cma, nr_pages, 0)) {
		pages = kept.pages;
		flags &= ~ION_FLAG_NOZEROED;	/* another program's picture: always clear */
		n_reuse++;
	} else {
		pages = cma_alloc(cma_heap->cma, nr_pages, align, false);
		if (!pages && j3_keep_drop(cma_heap->cma, 0))
			pages = cma_alloc(cma_heap->cma, nr_pages, align, false);
		n_new++;
	}
	if (!pages) {
''')
rep('''	if (!unprot_err)
		cma_release(cma_heap->cma, sg_page(buffer->sg_table->sgl),
			    nr_pages);
''', '''	if (!unprot_err &&
	    (protected || !j3_keep_put(cma_heap->cma, sg_page(buffer->sg_table->sgl),
				       nr_pages)))
		cma_release(cma_heap->cma, sg_page(buffer->sg_table->sgl),
			    nr_pages);
''')
open(p, 'w').write(s); print('ok')
