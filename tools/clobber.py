#!/usr/bin/env python3
"""clobber.py ELF...: code that reads d1 or a1 after a call without setting
it first: GCC 13 does
that at times (relayout_change, src/user/edit.c). Up to the next label only.
A function that returns 64 bits (a double, in d0/d1) is reported too, though
right: calc.elf is not worth looking at."""
import re, subprocess, sys
n = 0
for f in sys.argv[1:]:
    out = subprocess.run(['/opt/m68k/bin/m68k-elf-objdump', '-d', '-j', '.text', f], capture_output=True, text=True).stdout
    tgt = set(re.findall(r'\t(?:b|j|db)\w+\s+.*?\b([0-9a-f]+) <', out))
    fn, dead = '', set()
    for l in out.split('\n'):
        m = re.match(r'[0-9a-f]+ <(.*)>:', l)
        if m: dead = set(); fn = fn if m[1].startswith('.L') else m[1]; continue
        m = re.match(r'\s*([0-9a-f]+):\t[0-9a-f ]+\t(\w+)\s*(.*)', l)
        if not m or fn.startswith(('K_', '.LC')): continue
        at, op, arg = m[1], m[2], re.sub(r'<.*?>', '', m[3])
        if at in tgt: dead = set()
        if op in ('jsr',) or op.startswith('bsr'):
            dead = {'%d1', '%a1'}; continue
        if re.match(r'(bra|jmp|rt)', op): dead = set(); continue
        for r in list(dead):
            if r not in arg: continue
            parts = re.split(r',(?![^(]*\))', arg)
            last = parts[-1].strip()
            sets = last == r and (op.startswith(('move', 'lea', 'clr', 'bfext', 'mvs', 'mvz')) or re.match(r's(eq|ne|l[est]|g[et]|h[is]|cc|cs|pl|mi|vc|vs|f|t)$', op) or op.startswith('sub') and parts[0] == r)
            if sets and not any(r in p for p in parts[:-1]) or sets and op.startswith('sub'):
                dead.discard(r); continue
            if op.startswith('mul') and len(parts) == 3 and r == parts[1].strip(): dead.discard(r); continue
            if op.startswith('movem'): dead.discard(r); continue
            print(f, fn, at, op, arg); n += 1; dead.discard(r)
print(n, 'found')
sys.exit(n > 0)
