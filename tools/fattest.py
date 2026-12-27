#!/usr/bin/env python3
"""fattest.py SEEDS - kernel/fat.c against mtools and fsck.fat: random work on
a PC disk's image, then what is on it must be what a dictionary says"""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T = tempfile.mkdtemp(); X = T + '/fattest'
subprocess.check_call(['gcc', '-O1', '-g', '-fsanitize=address,undefined', '-Wall', '-o', X, H + '/test/fat/fattest.c', H + '/kernel/fat.c'])
env = dict(os.environ, MTOOLS_SKIP_CHECK='1', LC_ALL='C.UTF-8')
def one(seed):
    R = random.Random(seed); D = f'{T}/{seed}'; os.mkdir(D); img = D + '/a.img'; spt = R.choice([9, 9, 18]); own = R.random() < .5
    open(img, 'wb').write(b'\xF6' * (160 * spt * 512) if own else bytes(160 * spt * 512))
    cmds, want = [], []
    def do(c, w): cmds.append('\t'.join(c)); want.append(w)
    if own: do(['init', str(spt), 'PRUEBA'], 'init 0')
    else: subprocess.check_call(['mformat', '-i', img, '-f', str(spt * 80), '-v', 'PRUEBA', '::'], env=env)
    dirs, files = [''], {}                     # full names in lower case -> data
    def name():
        k = R.random()
        if k < .5: return ''.join(R.choice('ABCDEFGH123') for _ in range(R.randint(1, 8))) + R.choice(['', '.TXT', '.C'])
        return R.choice(['Carta larga a ', 'Un nombre de verdad ', 'x.y.']) + str(R.randint(1, 40)) + R.choice(['.txt', '', '.jpeg', ' con otro final bastante largo.doc'])
    size = 0
    for i in range(R.randint(30, 160)):
        k = R.random(); d = R.choice(dirs); p = d + '\\' + name(); low = p.lower()
        isdir = low in [x.lower() for x in dirs]
        if k < .45 and not isdir and size < 160 * spt * 512 * .6:
            data = R.randbytes(R.choice([0, 1, 511, 512, 1024, R.randint(1, 60000)])); f = f'{D}/s{i}'; open(f, 'wb').write(data)
            do(['put', f, p], 'put 0'); size += len(data) + 1024 - len(files.get(low, (0, b''))[1]); files[low] = (p if low not in files else files[low][0], data)
        elif k < .55 and files:
            q = R.choice(list(files)); old = files[q][1]; at = R.randint(0, len(old)); data = R.randbytes(R.randint(1, 3000)); f = f'{D}/m{i}'; open(f, 'wb').write(data)
            do(['mod', f, q, str(at)], 'mod 0'); files[q] = (files[q][0], old[:at] + data + old[at + len(data):]); size += 3000
        elif k < .7 and files:
            q = R.choice(list(files)); do(['del', q], 'del 0'); size -= len(files[q][1]); del files[q]
        elif k < .8 and not isdir and low not in files and len(dirs) < 12 and d.count('\\') < 4: do(['md', p], 'md 0'); dirs.append(p)
        elif k < .92 and files:
            q = R.choice(list(files))
            if low in files or isdir: do(['mv', q, p], 'mv 5' if low != q else 'mv 0')
            else: do(['mv', q, p], 'mv 0'); files[low] = (p, files.pop(q)[1])
            if low == q: files[low] = (p, files[q][1])
        elif len(dirs) > 1:
            q = R.choice(dirs[1:]); l = q.lower() + '\\'
            full = any(x.startswith(l) for x in files) or any(x.lower().startswith(l) for x in dirs)
            do(['rd', q], 'rd 5' if full else 'rd 0')
            if not full: dirs.remove(q)
        if R.random() < .05: do(['flush'], 'flush 0')
    for n, q in enumerate(list(files)[:8]): do(['get', q, f'{D}/g{n}'], 'get 0')
    do(['label', 'Otra prueba'], 'label 0')
    r = subprocess.run([X, img], input='\n'.join(cmds) + '\n', capture_output=True, text=True, encoding='latin-1')
    got = r.stdout.split('\n'); bad = []
    if r.returncode or r.stderr: bad.append(r.stderr[:1500])
    for c, w, g in zip(cmds, want, got[1:]):
        if w != g: bad.append(f'{c}: {g}, not {w}'); break
    k = subprocess.run(['fsck.fat', '-n', '-v', img], capture_output=True, text=True)
    if k.returncode: bad.append(k.stdout[-900:])
    for n, q in enumerate(list(files)[:8]):
        if not bad and open(f'{D}/g{n}', 'rb').read() != files[q][1]: bad.append('read ' + q)
    if not bad:
        os.mkdir(D + '/o'); subprocess.run(['mcopy', '-s', '-n', '-i', img, '::*', D + '/o'], env=env, capture_output=True)
        there = {}
        for b, ds, fs in os.walk(D + '/o'):
            for f in fs: there[(b[len(D) + 2:] + '/' + f).replace('/', '\\')] = open(b + '/' + f, 'rb').read()
        a = {k: v for k, v in there.items()}; b = {v[0]: v[1] for v in files.values()}
        n = lambda m: {k.lower(): v for k, v in m.items()}
        if n(a) != n(b): bad.append(f'mtools sees {sorted(set(n(a)) ^ set(n(b)))[:6]}, {sum(n(a).get(k) != v for k, v in n(b).items())} differ')
        lab = subprocess.run(['mlabel', '-s', '-i', img, '::'], env=env, capture_output=True, text=True).stdout
        if 'OTRA PRUEBA' not in lab: bad.append(lab)
    return seed, len(cmds), bad
n = int(sys.argv[1]); fails = 0
with ThreadPoolExecutor(4) as ex:
    for s, c, b in ex.map(one, range(1, n + 1)):
        if b: fails += 1; print('seed', s, c, 'commands:', *b, sep='\n  ')
print(n, 'seeds,', fails, 'with errors'); subprocess.call(['rm', '-r', T])
