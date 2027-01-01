#!/usr/bin/env python3
"""The package chess: the numbers of positions that everybody gets (perft), whole games in which python-chess looks at every move and at the
end, mates that it has to find, the time for a move, and the board on the screen.  chessgame.py RUN.sh ROOT, or chessgame.py board. pip install chess"""
import os, subprocess, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from play import *
import chess; D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = sys.argv[1] == 'board'
subprocess.run([sys.executable, D + '/kit/picobuild', D + '/packages/chess/chess.c', '-o', '/tmp/chess.flat'], check=True, stdout=subprocess.DEVNULL)
if B: subprocess.run([x for x in BOARD if x != '-tt'] + ['cat > /tmp/chess; chmod 755 /tmp/chess'], stdin=open('/tmp/chess.flat', 'rb'), check=True); cmd = lambda a: BOARD + ['/tmp/chess ' + a]
else: subprocess.run(['cp', '/tmp/chess.flat', sys.argv[2] + '/tmp/chess'], check=True); cmd = lambda a: [sys.argv[1], '-c', '/lib/flat /tmp/chess ' + a]
def out(a, t=300): return subprocess.run(cmd(a), capture_output=True, text=True, timeout=t, stdin=subprocess.DEVNULL).stdout.replace('\r', '').split('\n')[:-1]
START = chess.STARTING_FEN
for fen, d, n in [(START, 4, 197281), ('r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1', 3, 97862), ('8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1', 5 - B, 674624 if not B else 43238), ('r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1', 4 - B, 422333 if not B else 9467), ('rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8', 3, 62379), ('r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10', 3, 89890)]: ok(f'{n} positions, {d} deep', out(f'perft {d} "{fen}"'), [str(n)])
def ending(b): return ('Mate. White wins' if b.turn == chess.BLACK else 'Mate. Black wins') if b.is_checkmate() else 'Stalemate: a draw' if b.is_stalemate() else 'Three times the same: a draw' if b.is_repetition(3) else '50 quiet moves: a draw' if b.halfmove_clock >= 100 else 'Nobody can win: a draw' if b.is_insufficient_material() else None
slowest = 0
for fen, n, ms in ((START, 30, 400),) if B else ((START, 280, 60), (START, 280, 25), ('8/8/8/4k3/8/8/3QK3/8 w - - 0 1', 90, 80), ('8/P6k/8/8/8/8/p6K/8 w - - 0 1', 200, 40), ('4k3/8/8/8/8/8/8/3BK3 w - - 0 1', 5, 20), ('8/5k2/8/8/2p5/8/1P3K2/8 w - - 98 80', 9, 30), ('r3k2r/pppppppp/8/8/8/8/PPPPPPPP/R3K2R w KQkq - 0 1', 250, 30)):
    b = chess.Board(fen); wrong = None; said = None; kinds = set()
    for l in out(f'play {ms} {n} "{fen}"'):
        w = l.split()
        if len(w) != 5 or not w[3].isdigit(): said = l; break
        m = chess.Move.from_uci(w[0]); slowest = max(slowest, int(w[4]) - ms)
        if m not in b.legal_moves or ending(b): wrong = (b.fen(), l); break
        kinds |= {'castling'} if b.is_castling(m) else {'in passing'} if b.is_en_passant(m) else {'becomes'} if m.promotion else set(); b.push(m)
    ok(f'a game of {len(b.move_stack)} moves, {said or "not over yet"} {" ".join(sorted(kinds))}', (wrong, said), (None, ending(b)))
ok('longest over the time, ms', slowest, lambda x: x < (60 if B else 40))
for fen, ms, best in (('6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1', 400, ('a1a8',)), ('r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4', 400, ('h5f7',)), ('kbK5/pp6/1P6/8/8/8/8/R7 w - - 0 1', 3000, ('a1a6',)), ('3k4/8/3K4/8/8/8/8/5R2 w - - 0 1', 400, ('f1f8',)), ('4k3/8/8/3q4/8/4N3/8/4K3 w - - 0 1', 400, ('e3d5',))): ok(f'finds {best[0]}', out(f'play {ms} 1 "{fen}"')[0].split()[0], lambda m: m in best)
q = 1.2 if B else .25; screen = lambda p, i=-1: p.at[i]; w = .6 if B else .15
p = Play(cmd('1'), [DOWN * 0 + LEFT * 0 + '\r', UP * 2 + '\r', 1.5, 'x', w, 'u', 't', 'q'], 60, 20, quiet=w, limit=90); s = p.at
glyphs = lambda l: [c for c in l if c in 'PNBRQK']
ok('the screen at the start', (len(glyphs(s[0][1])), s[0][1].split()[0], s[0][9].split(), 'White moves' in s[0][11]), (8, '8', list('abcdefgh'), True))
ok('e2e4 is there, and an answer', (s[2][5][3 + 4 * 3 + 1], ' deep, ' in s[2][12], 'White moves' in s[2][11]), ('P', True, True)); ok('u takes both back', (glyphs(s[3][7]), glyphs(s[3][5]), glyphs(s[3][2])), (['P'] * 8, [], ['P'] * 8)); ok('t turns it, q leaves', (s[4][9].split(), p.code), (list('hgfedcba'), 0))
p = Play(cmd('1'), ['\r', UP * 3 + '\r', 'q'], 60, 20, quiet=w); ok('e2e5 is not allowed', (glyphs(p.at[1][4]), 'White moves' in p.at[1][11]), ([], True))
p = Play(cmd('1 black'), [1, 'x', 'q'], 60, 20, quiet=1); ok('black: the board begins', 'Black moves' in p.at[0][11] and ' deep, ' in p.at[0][12] and p.at[0][9].split()[0] == 'h'); ok('a wrong word', out('king'), ['usage: chess [1 to 6] [black]'])
import re; ARTS = [dict(zip('.PNBRQK', re.findall(r'"([^"]{%d})"' % (n - 1), open(D + '/packages/chess/chess.c').read().split(f'[][{n}]')[1].split(';')[0]))) for n in (19, 11)]
def pictures(p, T=3, N=6):       # what stands on the large board, read back from its blocks; upper case is white
    o = ''
    for r in range(8):
        for f in range(8):
            v = ''.join(dict(zip('█▀▄▌▐ ', '#^_[] ')).get(p.term.buffer[r * T + y][3 + f * N + x].data, ' ' if (r, y, x) == (7, T - 1, 0) else '?') for y in range(T) for x in range(N)); ART = ARTS[T == 2]
            n = next((a for a in ART if ART[a] == v), '?'); o += n if p.term.buffer[r * T + T - 1][5 + f * N].fg == 'ffffff' or n == '.' else n.lower()
        o += '/'
    return o
for W, H, T, N in ((80, 24, 3, 6), (76, 24, 3, 6), (54, 28, 3, 6), (120, 40, 3, 6), (72, 19, 2, 5), (64, 16, 2, 5), (46, 21, 2, 5)):       # 72 x 19: a terminal on the desktop
    p = Play(cmd('1'), ['x'], W, H, quiet=w, first=20, end=.3); a = ' '.join(p.lines()); ok(f'a window of {W} x {H}: pictures', (pictures(p, T, N), 'White moves' in a, 'q leave' in a, ''.join(p.term.buffer[8 * T - 1][3 + N * i].data for i in range(8)).replace('▀', 'd')), ('rnbqkbnr/pppppppp/' + '......../' * 4 + 'PPPPPPPP/RNBQKBNR/', True, True, 'abcdefgh'))
p = Play(cmd('1'), ['\r', UP * 2 + '\r', 1.5, 'x', w, 'u', RIGHT * 2 + DOWN * 2, 'q'], 80, 24, quiet=w, limit=90); o = pictures(type('P', (), dict(term=p.term))) if 0 else p.at[2]; ok('a move on 80 x 24: nothing scrolls, the answer is beside the board', (o[0][1:2] == ' ', [l[1:2] for l in o[1::3]], ' deep,' in ' '.join(l[53:] for l in o)), (True, list('87654321'), True))
p = Play(cmd('1'), [(54, 28), (53, 28), 'q'], 60, 20, quiet=w); ok('from letters to pictures and back with the size of the window: nothing is broken', p.code, 0)
p = Play(cmd('1'), ['l', 'l', 'q'], 80, 24, quiet=w); ok('l: letters and back', (p.at[0][1].split()[1:], pictures(p)[:9] if 0 else '█' in '\n'.join(p.at[1])), (list('RNBQKBNR'), True))
ok('only signs that the fonts of Windows, macOS and Linux have', set(c for c in p.raw.decode() if ord(c) > 126) - set('█▀▄▌▐·'), set())
p = Play(cmd('1'), ['\x03'], 60, 20); ok('Ctrl-C', p.raw.endswith(b'\x1b[?1049l') and p.code in (0, -2, 130, 2))
done(*(['/tmp/chess'] if B else []))
