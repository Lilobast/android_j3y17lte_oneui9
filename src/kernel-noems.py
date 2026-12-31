# Samsung's EMS / fluid RT schedulers have no tables for the Exynos 7570 (their init is skipped), so every task went back to the core it ran on before, even a busy one.
# Off = the ordinary Linux choice (an idle core). Usage: kernel-noems.py <kernel source>
import sys
p=sys.argv[1]+'/kernel/sched/features.h'; s=open(p).read()
for a in ('SCHED_FEAT(EMS, true)','SCHED_FEAT(EXYNOS_FRT, true)'):
    b=a.replace('true','false')
    if a in s: s=s.replace(a,b)
    elif b not in s: sys.exit('not found: '+a)
open(p,'w').write(s); print('EMS and FRT off in',p)
