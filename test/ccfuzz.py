#!/usr/bin/env python3
"""Random C programs: cc (in the chroot of test/pc.sh) against gcc.  ccfuzz.py ROOT RUN.sh SEED COUNT"""
import random, subprocess, sys, os
root, run, seed, count = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
T = ['int', 'unsigned', 'short', 'unsigned short', 'signed char', 'unsigned char', 'int', 'unsigned', 'float', '_Bool']
class G:
    def __init__(s, r): s.r = r; s.n = 0; s.floats = r.choice([.02, .3, .6]); s.depth = 0; s.funcs = []; s.loop = 0
    def pick(s, l): return l[s.r.randrange(len(l))]
    def const(s): return s.pick(['0', '1', '2', '3', '7', '8', '15', '31', '100', '255', '256', '1000', '4095', '4096', '65535', '65536', '0x7fffffff', '0x80000000u', '0xffffffffu', '-1', '-2', '-128', '-300', '-5000', '123456789', "'a'", str(s.r.randrange(1 << 31)), str(s.r.randrange(-300, 300))])
    def ints(s, v): return [n for n, t in v if t != 'float']
    def e(s, v, d, i=True):
        """an expression; i: only whole numbers"""
        r = s.r.random()
        if d <= 0 or r < .12:
            if s.r.random() < .35 or not v: return s.const()
            return s.pick(s.ints(v) if i else [n for n, t in v])
        if r < .55:
            op = s.pick(['+', '-', '*', '&', '|', '^', '+', '-', '<', '<=', '>', '>=', '==', '!=', '&&', '||']); return '(%s %s %s)' % (s.e(v, d - 1), op, s.e(v, d - 1))
        if r < .61: return '(%s %s %s)' % (s.e(v, d - 1), s.pick(['/', '%']), '((%s & 1023) | 1)' % s.e(v, d - 1))
        if r < .68: return '(%s %s (%s & 31))' % ('(unsigned)' + s.e(v, d - 1) if s.r.random() < .5 else s.e(v, d - 1), s.pick(['<<', '>>']), s.e(v, d - 1))
        if r < .74: return '(%s %s)' % (s.pick(['-', '~', '!']), s.e(v, d - 1))
        if r < .80: return '(%s ? %s : %s)' % (s.e(v, d - 1), s.e(v, d - 1), s.e(v, d - 1))
        if r < .86: return '((%s)%s)' % (s.pick([t for t in T if t != 'float']), s.e(v, d - 1))
        if r < .94: return s.pick(['ga', 'gu', 'gs', 'gb'])[:2] + ('[%s & 7]' % s.e(v, d - 1) if s.r.random() < .8 else '[%d]' % s.r.randrange(8))
        if r < .97: return '(%s, %s)' % (s.assign(v, d - 1), s.e(v, d - 1)) if 0 else s.pick(['pt.x', 'pt.c', 'pt.s', 'pp->x', 'pp->u', 'ps[%s & 3].x' % s.e(v, d - 1), 'ps[%s & 3].s' % s.e(v, d - 1), '*(gp + (%s & 3))' % s.e(v, d - 1)])
        if r < .985: return '(%s %s %s)' % (s.fl(v, 2), s.pick(['<', '<=', '>', '>=', '==', '!=', '&&', '||']), s.fl(v, 2))
        return '(toi(%s) %s %s)' % (s.fl(v, 3), s.pick(['+', '^']), s.e(v, d - 1))
    def fl(s, v, d):
        f = [n for n, t in v if t == 'float']; r = s.r.random()
        if d <= 0 or r < .1: return s.pick(f * 2 + ['1.5f', '0.25f', '3.0f', '-2.0f', '0.1f', '1e-3f', '12345.678f', 'gf[%s & 7]' % s.e(v, 1), 'gf[%d]' % s.r.randrange(8), 'ps[%s & 3].f' % s.e(v, 1), 'pt.f', 'pp->f'])
        if r < .72: return '(%s %s %s)' % (s.fl(v, d - 1), s.pick(['+', '-', '*', '/', '+', '*']), s.fl(v, d - 1))
        if r < .78: return '(float)(%s)' % s.e(v, 1)
        if r < .84: return '(- %s)' % s.fl(v, d - 1)
        if r < .90: return s.pick(['fabsf', 'sqrtf']) + '(%s)' % s.fl(v, d - 1)
        return '(%s ? %s : %s)' % (s.e(v, 1), s.fl(v, d - 1), s.fl(v, d - 1))
    def lv(s, v, d):
        if s.r.random() < .7:
            c = [n for n, t in v if t != 'float' and not n.startswith('i')]
            if c: return s.pick(c)
        return s.pick(['ga[%s & 7]' % s.e(v, d - 1), 'gu[%s & 7]' % s.e(v, d - 1), 'gs[%s & 7]' % s.e(v, d - 1), 'gb[%s & 7]' % s.e(v, d - 1), 'pt.x', 'pt.c', 'pt.s', 'pp->u', 'ps[%s & 3].x' % s.e(v, d - 1), 'ps[%s & 3].c' % s.e(v, d - 1), 'gp[%s & 3]' % s.e(v, d - 1)])
    def assign(s, v, d):
        f = [n for n, t in v if t == 'float']; r = s.r.random()
        if r < s.floats: l = s.pick(f * 3 + ['gf[%s & 7]' % s.e(v, 1), 'ps[%s & 3].f' % s.e(v, 1), 'pt.f', 'pp->f']); return '%s %s %s' % (l, s.pick(['=', '=', '+=', '-=', '*=', '/=']), s.fl(v, 3))
        l = s.lv(v, d); r = s.r.random()
        if r < .5: return '%s = %s' % (l, s.e(v, d))
        if r < .8: return '%s %s= %s' % (l, s.pick(['+', '-', '*', '&', '|', '^']), s.e(v, d))
        if r < .85: return '%s %s= (%s & 15)' % (l, s.pick(['<<', '>>']), s.e(v, d))
        return s.pick(['%s++', '%s--', '++%s', '--%s']) % l
    def st(s, v, d, ind):
        r = s.r.random(); t = '\t' * ind
        if r < .1 and s.funcs: f = s.pick(s.funcs); a = ', '.join(s.fl(v, 2) if y == 'float' else s.e(v, 2) for y in f[2]); return t + ('r = toi(%s(%s));\n' % (f[0], a) if f[3] == 'float' else 'r = %s%s(%s);\n' % (s.pick(['', 'r + ', 'r - ', '(short)', '!', 'r * ']) if s.r.random() < .5 else '', f[0], a))
        if d <= 0 or r < .4: return t + s.pure(v, s.r.randrange(1, 5)) + ';\n'
        if r < .55: return t + 'if (%s) {\n%s%s}%s\n' % (s.e(v, 3), s.body(v, d - 1, ind + 1), t, ' else {\n%s%s}' % (s.body(v, d - 1, ind + 1), t) if s.r.random() < .5 else '')
        if r < .72 and s.depth < 3:
            s.n += 1; i = 'i%d' % s.n; s.depth += 1; b = s.body(v + [(i, 'int')], d - 1, ind + 1); s.depth -= 1
            x = s.r.random(); ex = t + '\tif (%s) %s;\n' % (s.e(v + [(i, 'int')], 2), s.pick(['break', 'continue'])) if s.r.random() < .3 else ''
            if x < .6: return t + 'for (int %s = 0; %s < %d; %s++) {\n%s%s%s}\n' % (i, i, s.r.randrange(1, 9), i, ex, b, t)
            if x < .8: return t + '{ int %s = %d; while (%s-- > 0) {\n%s%s%s} }\n' % (i, s.r.randrange(1, 9), i, ex, b, t)
            return t + '{ int %s = %d; do {\n%s%s%s} while (--%s > 0); }\n' % (i, s.r.randrange(1, 9), ex, b, t, i)
        if r < .8:
            c = s.r.sample([0, 1, 2, 3, 4, 5, 300, -1, 70000], 4); o = t + 'switch (%s) {\n' % ('(%s) & 7' % s.e(v, 2) if s.r.random() < .7 else s.e(v, 2))
            for k in c: o += t + 'case %d:\n%s%s' % (k, s.body(v, d - 1, ind + 1), t + '\tbreak;\n' if s.r.random() < .7 else '')
            return o + (t + 'default:\n' + s.body(v, d - 1, ind + 1) if s.r.random() < .6 else '') + t + '}\n'
        if r < .85: return t + s.pick(['pt = ps[%s & 3]', 'ps[%s & 3] = pt', 'pp = &ps[%s & 3]', 'gp = ga + (%s & 3)']) % s.pure(v, 2, True) + ';\n'
        s.n += 1; n = 'v%d' % s.n; y = s.pick(T); s.new = (n, y)
        return t + '%s %s = %s;\n' % (y, n, s.fl(v, 2) if y == 'float' else s.e(v, 3))
    # an order of evaluation that is open would give false alarms: calls and assignments inside only when alone
    def pure(s, v, d, e=False): return s.e(v, d) if e else s.assign(v, d)
    def body(s, v, d, ind):
        v = list(v); o = ''
        for _ in range(s.r.randrange(1, 4)):
            s.new = None; o += s.st(v, d, ind)
            if s.new and o.rstrip().endswith(';') and (s.new[0] + ' = ') in o.split('\n')[-2]: v.append(s.new)
        return o
    def func(s, i):
        n = s.r.randrange(0, 7); y = [s.pick(T) for _ in range(n)]; v = [('p%d' % k, y[k]) for k in range(n)]; rt = s.pick(T)
        o = 'static %s f%d(%s)\n{\n\t%sint r = 0;\n' % (rt, i, ', '.join('%s p%d' % (y[k], k) for k in range(n)) or 'void', ''); v.append(('r', 'int')); o += '\tif (++calls > 3000) return 1;\n'
        o += s.body(v, 3, 1) + s.body(v, 3, 1) + '\treturn %s;\n}\n' % (s.fl(v, 3) if rt == 'float' else s.e(v, 3)); s.funcs.append(('f%d' % i, n, y, rt)); return o
def program(sd):
    r = random.Random(sd); g = G(r); g.e0 = g.e
    o = '#include <stdio.h>\n#include <math.h>\nstruct s { int x; unsigned u; short s; signed char c; float f; } pt, ps[4], *pp = &pt;\nint ga[40] = { 1, -2, 3 }, *gp = ga, calls; unsigned gu[8] = { 5, 0xffffffff }; short gs[60] = { -7, 9 }; unsigned char gb[8] = { 200, 3 }; float gf[40] = { 1.25f, -3, 1e3f };\nstatic int toi(float x) { return x > -1e6f && x < 1e6f ? (int)x : 7; }\nstatic int bits(float x) { union { float f; int i; } u; u.f = x; return x != x ? 99 : u.i; }\n'
    for i in range(r.randrange(2, 6)): o += g.func(i)
    o += 'int main(void)\n{\n\tint i; unsigned h = 0;\n'
    for f, n, y, rt in g.funcs:
        for _ in range(2): o += '\tcalls = 0; printf("%%d\\n", %s(%s(%s)));\n' % ('bits' if rt == 'float' else '(int)', f, ', '.join(g.pick(['1.5f', '-2.25f', '1e5f', '0']) if t == 'float' else g.const() for t in y))
    return o + '\tfor (i = 0; i < 8; i++) h = h * 31 + ga[i], h = h * 31 + gu[i], h = h * 31 + gs[i], h = h * 31 + gb[i];\n\tfor (i = 0; i < 4; i++) h = h * 31 + ps[i].x + ps[i].u * 3 + ps[i].s * 5 + ps[i].c * 7 + bits(ps[i].f), h = h * 31 + bits(gf[i]) + bits(gf[i + 4]);\n\tprintf("%u %d %u %d %d\\n", h, pt.x, pt.u, pt.s, pt.c);\n\treturn 0;\n}\n'
d = root + '/root/fz'; os.makedirs(d, exist_ok=True); bad = 0
B = 40
for a in range(seed, seed + count, B):
    good = []
    for sd in range(a, min(a + B, seed + count)):
        src = '%s/%d.c' % (d, sd); open(src, 'w').write(program(sd)); outs = []
        for cc, opt in (('gcc', '-O0'), ('gcc', '-O2'), ('clang', '-O0')):
            exe = '/tmp/fz_%d' % sd
            subprocess.run([cc, '-w', opt, '-fwrapv', '-funsigned-char', '-fno-strict-aliasing', '-ffp-contract=off', '-o', exe, src, '-lm'], check=True)
            try: outs.append(subprocess.run([exe], capture_output=True, timeout=5).stdout)
            except subprocess.TimeoutExpired: outs.append(None)
            os.remove(exe)
        if outs[0] is None or len(set(outs)) > 1: os.remove(src); continue      # the order of evaluation decides here: no test
        good.append((sd, outs[0].decode()))
    sh = 'cd /root/fz; ' + ''.join('echo "== %d"; cc %d.c -o p$$ && timeout 10 ./p$$; echo "rc $?"; ' % (sd, sd) for sd, _ in good)
    got = subprocess.run([run, '-c', sh], capture_output=True, text=True, errors='replace', timeout=400).stdout.split('== ')[1:]
    for (sd, want), g in zip(good, got):
        if g != '%d\n%src 0\n' % (sd, want): bad += 1; print('DIFFERENT', sd, repr(g[:200]), repr(want[:120]))
        else: os.remove('%s/%d.c' % (d, sd))
    print(a, len(good), 'bad so far', bad, flush=True)
