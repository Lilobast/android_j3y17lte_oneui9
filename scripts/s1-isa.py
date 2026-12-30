#!/usr/bin/env python3
"""Stage 1: find arm64 code that a Cortex-A53 (ARMv8.0 + crc/crypto) can't run.
Usage: s1-isa.py <objdump> <out.tsv> <dir-or-file>...
An instruction counts as guarded when a branch on w16/x16 just before it selects it (compiler outline-atomics helper).
Compare the unguarded counts with our own LOS 24 build: libraries with hand-written CPU dispatch show up in both."""
import collections, os, re, struct, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
LSE = r'(?:cas(?:p)?(?:a|l|al)?[bh]?|(?:ld|st)(?:add|clr|eor|set|smax|smin|umax|umin)(?:a|l|al)?[bh]?|swp(?:a|l|al)?[bh]?)'
GROUPS = [('lse', LSE), ('rcpc', r'ldap(?:r|ur)s?[bhw]*'), ('dotprod', r'[us]dot'), ('pauth', r'(?:reta[ab]|e?reta[ab]|bra[ab]z?|blra[ab]z?|ldra[ab])'),
          ('rdma', r'sqrdml[as]h'), ('i8mm', r'(?:[us]mmla|usmmla|usdot|sudot)'), ('sve', r'(?:ptrue|whilel[ot]|cnt[bhwd]|rdvl|ld1[bhwd]|st1[bhwd])'),
          ('mops', r'(?:cpy|set)[fpmeg]+[a-z]*')]
RX = [(n, re.compile(r'^' + p + r'$')) for n, p in GROUPS]
def arm64(p):
    try:
        if os.path.islink(p) or not os.path.isfile(p): return False
        with open(p, 'rb') as f: h = f.read(20)
        return h[:5] == b'\x7fELF\x02' and struct.unpack_from('<H', h, 18)[0] == 183
    except OSError: return False
def scan(p):
    c = collections.Counter(); prev = collections.deque(maxlen=4); n = 0
    r = subprocess.Popen([OBJ, '-d', '--no-show-raw-insn', '--mattr=+all', p], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors='replace')
    for line in r.stdout:
        t = line.split(None, 3)
        if len(t) < 2 or not t[0].endswith(':'): continue
        op = t[1]; args = ' '.join(t[2:]); n += 1
        for g, rx in RX:
            if rx.match(op):
                guarded = any(o in ('cbz', 'cbnz', 'tbz', 'tbnz') and re.match(r'[wx]1[67],', a) for o, a in prev)
                c[('g:' if guarded else 'u:') + g] += 1; break
        prev.append((op, args))
    return p, n, c, r.wait()
OBJ = sys.argv[1]
out, roots = sys.argv[2], sys.argv[3:]
files = sorted({f for r in roots for f in ([r] if os.path.isfile(r) else (os.path.join(d, x) for d, _, fs in os.walk(r) for x in fs)) if arm64(f)}, key=os.path.getsize, reverse=True)
if not files: sys.exit('no arm64 ELF files found')
bad = 0; fail = 0; rows = []
with ProcessPoolExecutor(max(1, min(8, (os.cpu_count() or 2) - 2))) as ex:
    for p, n, c, rc in ex.map(scan, files, chunksize=1):
        u = sum(v for k, v in c.items() if k[0] == 'u'); bad += u > 0; fail += rc != 0 or n == 0
        rows.append((u, p, n, ' '.join(f'{k}={v}' for k, v in sorted(c.items()))))
rows.sort(reverse=True)
with open(out, 'w') as f:
    for r in rows: f.write('\t'.join(map(str, r)) + '\n')
print(f'{len(files)} arm64 files, {bad} with unguarded newer instructions, {fail} not disassembled')
for r in rows[:25]: print(*r, sep='\t')
