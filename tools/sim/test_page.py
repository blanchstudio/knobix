#!/usr/bin/env python3
"""Sequencer pages (v1.5): drives tools/sim/dev (build it with scripts/test-firmware.sh). Usage: test_page.py [path to dev]"""
import os, random, re, subprocess, sys
DEV = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'dev')
HDR = 'f0 7d 4b 58 '
VIEW = re.compile(r'f0 7d 4b 58 47 ((?:[0-9a-f]{2} ){3}[0-9a-f]{2}) f7', re.I)
class Kb:
    def __init__(s): s.views = []; s.p = subprocess.Popen([DEV], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
    def c(s, l):
        s.p.stdin.write(l + '\n'); r = s.p.stdout.readline()
        assert r, 'the simulator stopped'
        r = r[1:].strip(); s.views += VIEW.findall(r)
        return ' '.join(VIEW.sub(' ', r).split()) # what the page shows, for the editor: kept apart
    def sx(s, *b): return [int(x, 16) for x in s.c('S ' + HDR + ' '.join('%02x' % x for x in b) + ' f7').split()]
    def read(s):
        o = []
        for a in range(0, 2000, 32):
            n = min(32, 2000 - a); o += s.sx(2, a & 127, a >> 7, n)[8:-1]
        return o
    def write(s, d):
        for a in range(0, 2000, 32):
            n = min(32, 2000 - a); s.sx(3, a & 127, a >> 7, n, *d[a:a + n])
        return s.sx(4)[5]
    def tap(s, k, ms=50): a = s.c('K %d' % k); b = s.c('T %d' % ms); d = s.c('U %d' % k); return ' '.join(x for x in (a, b, d) if x)
    def click(s, n=2): s.c('P %d' % n); s.c('T 40'); s.c('Q %d' % n)
    def led(s): return s.c('L').split()
    def clocks(s, n):
        o = []
        for i in range(n):
            x = (s.c('T 20') + ' ' + s.c('S f8')).strip()
            if x: o.append((i, x))
        return o
def rec(name='Bass', ln=16, bars=1, root=0, scale=0, oct=2, cond=False, chord=False):
    w = 4 if cond else 3; size = 25 + bars * 2 + bars * ln * w
    return [size & 127, size >> 7] + [ord(c) for c in name.ljust(12, '\0')] + [(8 if chord else 0) | (32 if cond else 0), 0, 0, 0, ln, bars, 50, 50, 0, 120, 1] + [root, scale | oct << 3] * bars + [0] * (bars * ln * w)
def setup(kb, recs, key4=None, page=1, ch=1, seq=0, color=4):
    d = kb.read(); d[4 + page] = color
    for j in range(12): d[16 + (4 + page * 12 + j) * 6:][:0]; d[16 + (4 + page * 12 + j) * 6:22 + (4 + page * 12 + j) * 6] = [16, seq, ch, 0, 0, 127] if j == 0 else [16, 0, 0, 0, 0, 127]
    if key4 is not None: d[16 + 24:16 + 30] = [4, key4, 5, 0, 0, 3]
    pool = sum(recs, []); d[416:] = pool + [0] * (1584 - len(pool))
    return kb.write(d)
fails = 0
def ok(c, t, extra=''):
    global fails
    print(('OK   ' if c else 'FAIL ') + t + ('' if c else '  ' + str(extra))); fails += not c
W, OFF, DIM, RED = '160,160,160', '0,0,0', '5,5,5', '160,0,0'
kb = Kb(); kb.c('T 2000')
h = kb.sx(1); ok(h[10] == 15, 'HELLO: features = Hold + Sequencer pages + Follow master + muted steps', h)
ok(setup(kb, [rec()], key4=0) == 0, 'a Sequencer page is accepted')
d = kb.read(); bad = d[:]; bad[16 + (4 + 12 + 5) * 6] = 0; ok(kb.write(bad) == 1, 'half a Sequencer page is refused')
bad = d[:]; bad[16] = 16; ok(kb.write(bad) == 1, 'the top row alone cannot be a Sequencer page')
ok(kb.read() == d, 'a refused write changes nothing')
kb.click(1) # next page
L = kb.led(); ok(L == [DIM] * 16, 'the page opens on 16 empty steps, no FX', L)
r = kb.c('K 0'); ok(r == '91 24 58', 'new step: note sent at once on the page channel (C1, 88)', r)
r = kb.c('T 250'); ok('81 24 00' in r, 'the preview ends by itself', r); kb.c('U 0')
ok(kb.led()[0] == '0,73,94', 'the step is lit', kb.led())
r = kb.tap(0); ok(r == '' and kb.led()[0] == '37,37,37', 'tap again: muted, no note', r); kb.c('K 0'); kb.c('P 0'); kb.c('Q 0'); kb.c('U 0'); ok(kb.led()[0] == DIM, 'deleted')
kb.c('T 500'); kb.c('K 3')
r = kb.c('E 0 1'); ok(r == '81 24 00 91 26 58', 'held + small left knob: next note of the scale (D)', r)
L = kb.led(); ok(L[12 + 1] == W and L[12] != DIM and L[8 + 3] != DIM, 'the note is shown on the pads layout', L)
r = kb.c('E 1 1'); ok(r == '81 26 00 91 26 7C', 'small right knob: velocity 124', r)
r = kb.c('E 1 1'); ok(r == '', 'at the maximum: nothing sent', r)
r = kb.c('E 2 0'); ok(r == '81 26 00 91 32 7C', 'big knob: octave up', r)
r = kb.c('E 2 0'); ok(r == '', 'one octave at most', r)
kb.c('P 2'); r = kb.c('E 2 1'); kb.c('Q 2'); ok(r == '', 'big knob pressed + turned: chance, nothing sent', r)
kb.c('U 3'); ok(kb.read()[416 + 27 + 9:416 + 27 + 12] == [2, 0, 1 | 4 | 16], 'stored in the sequence', kb.read()[416 + 27:416 + 27 + 16])
kb.c('T 400'); kb.c('K 5'); r = kb.c('T 1'); kb.c('U 5'); ok(kb.read()[416 + 27 + 15:416 + 27 + 18] == [2, 0, 5], 'a new step copies the last note edited (without its chance)', kb.read()[416 + 27 + 15:416 + 27 + 18])
kb.c('K 3'); kb.c('T 400'); kb.c('U 3'); ok(kb.read()[416 + 27 + 9] == 2, 'a step held without a change stays')
kb.c('K 3'); kb.c('K 5'); r = kb.c('E 1 0'); ok(r.endswith('91 32 58') and r.count('91') == 1, 'two steps held: both change, the last one is heard', r)
v = kb.read()[443:]; ok(v[11] & 1 == 0 and v[17] & 1 == 0, 'both velocities changed'); kb.c('U 3'); kb.c('U 5'); ok(kb.read()[443 + 9] == 2 and kb.read()[443 + 15] == 2, 'both stay')
# range of the note knob
kb.c('K 5'); hi = [kb.c('E 0 1') for _ in range(20)]; ok(hi[-1] == '' and '91 3C' in ''.join(hi), 'note knob stops at the top', hi)
lo = [kb.c('E 0 0') for _ in range(40)]; ok(lo[-1] == '' and '91 18' in lo[[i for i, x in enumerate(lo) if x][-1]], 'and at the bottom, going through the octaves', lo)
seqn = [int(x.split('91 ')[1][:2], 16) for x in lo if x]; ok(seqn == sorted(set(seqn), reverse=True), 'every notch goes down one note', seqn); kb.c('U 5')
kb.c('T 1000')
# bars and length
for _ in range(2): kb.c('E 1 1')
L = kb.led(); ok(L[:3] == [W, '0,125,160', '0,125,160'] and L[3] == OFF, '3 bars, bar 1 shown', L)
before = kb.read(); kb.c('E 0 1'); ok(kb.led()[1] == W, 'bar 2 shown'); kb.c('T 1000'); ok(kb.led() == [DIM] * 16, 'bar 2 is empty')
kb.tap(9); full = kb.read()
for _ in range(2): kb.c('E 1 0')
kb.c('T 1000'); ok(kb.read()[416 + 19] == 1 and kb.led()[3] != DIM, 'back to 1 bar: bar 1 shown')
for _ in range(2): kb.c('E 1 1')
ok(kb.read() == full, 'more bars again: the hidden steps are back')
for _ in range(14): kb.c('E 2 1')
ok(kb.read()[416 + 18] == 2, 'length 2'); kb.c('T 1000'); ok(kb.led()[2:] == [OFF] * 14, 'only 2 steps lit'); ok(kb.tap(7) == '', 'keys past the length do nothing')
for _ in range(20): kb.c('E 2 0')
ok(kb.read() == full, 'length 16 again: nothing lost')
# play / stop shared with the key
kb.c('T 1000'); kb.c('P 2'); kb.c('T 200'); kb.c('K 8'); kb.c('U 8'); kb.c('Q 2'); ok(kb.read() == full, 'big knob held + key: no step changed')
ok(any(x == '37,0,0' for i in range(40) for x in [kb.c('T 25'), kb.led()[2]]), 'waiting: empty steps blink red')
kb.c('S fa'); r = kb.clocks(96); on = [i for i, x in r if '91 ' in x]; ok(on == [18, 30], 'plays with the clock on the page channel: steps 4 and 6 of bar 1', r)
kb.c('E 0 0'); kb.c('E 0 0'); kb.c('T 1000')
kb.clocks(48 * 6 - 96); r = kb.clocks(1); L = kb.led(); ok(L[0] == W, 'white light on the playing step', L)
kb.click(0); L = kb.led(); a = L[4]; kb.clocks(12); b = kb.led()[4]; ok({a, b} == {OFF, '0,160,0'}, 'its key on page 1 blinks as playing', (a, b))
kb.tap(4); kb.click(1); kb.clocks(1); ok('160,0,0' in kb.led(), 'stopped from the key: red light until the end of the bar', kb.led())
kb.clocks(96); ok(kb.clocks(200) == [], 'stopped')
# key first, then page
kb.click(0); kb.tap(4); kb.click(1); r = kb.clocks(300); ok(any('95 ' in x for _, x in r) and not any('91 ' in x for _, x in r), 'started from the key: one playback, on the key channel', r)
kb.c('P 2'); kb.c('K 0'); kb.c('U 0'); kb.c('Q 2'); kb.clocks(100); ok(kb.clocks(300) == [], 'stopped from the page'); kb.c('S fc')
# save
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.sx(5); kb.click(1); kb.tap(2); cur = kb.read(); kb.c('R'); ok(kb.read() != cur, 'not saved: unplugging brings the old one back')
kb.tap(2); cur = kb.read()
kb.click(); kb.c('T 600'); kb.click(); kb.c('T 600'); kb.c('R'); ok(kb.read() != cur, 'two slow clicks do not save')
kb.tap(2); cur = kb.read(); kb.c('T 300'); kb.click(); kb.c('E 2 1'); kb.c('T 100'); kb.c('P 2'); kb.c('T 1'); kb.c('Q 2')
s = []
for t in range(160): s.append(kb.led() == [W] * 16); kb.c('T 10')
ed = [i * 10 for i in range(1, 160) if s[i] and not s[i - 1]]; ok(s[0] and len(ed) == 2 and abs(ed[0] - 500) <= 10 and abs(ed[1] - 1000) <= 10 and not s[-1], '3 blinks, one every 500 ms', ed)
kb.c('R'); ok(kb.read() == cur, 'double click: saved, and a slightly turned knob changed nothing')
# leaving the page, FX elsewhere
kb.click(0); ok(kb.led()[0] == RED, 'back on a control page: the FX are there')
r = kb.c('K 0'); kb.c('U 0'); kb.click(1); ok(r == 'B0 66 7F' and kb.c('E 0 1') == '', 'an FX left on stays on, the knobs belong to the page', r); kb.click(0); ok(kb.led()[0] == '0,0,160' and kb.c('E 0 1') == 'B0 6A 41', 'the FX is still selected afterwards')
# editor in sync
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.sx(2, 0, 0, 32); kb.click(1); kb.c('K 0'); r = kb.c('T 60'); kb.c('U 0'); ok('F0 7D 4B 58 46 01 F7' in r, 'the editor is told about the change', r)
ok(kb.sx(4)[5] == 1, 'APPLY refused until the editor has read it'); kb.read(); ok(kb.sx(4)[5] == 0, 'accepted after a read')
kb.c('T 300'); kb.click(); kb.c('T 50'); r = kb.c('P 2') + kb.c('T 50'); kb.c('Q 2'); ok('46 02 F7' in r, 'and about the save', r)
# memory full
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(), rec('B', bars=8), rec('C', bars=8), rec('D', bars=8), rec('E', bars=5)]); kb.read(); kb.click(1); n = kb.read()
for _ in range(8): kb.c('E 1 1')
m = kb.read(); ok(m[416 + 19] < 8 and RED in kb.led(), 'memory full: refused, red', m[416 + 19]); ok(kb.write(m) == 0, 'the settings stay valid')
for _ in range(8): kb.c('E 1 0')
ok(kb.read() == n, 'back to the start, the other sequences untouched')
# chords and conditions
kb = Kb(); kb.c('T 2000'); kb.sx(1); q = rec(cond=True, chord=True, scale=1); q[27:31] = [21, 0, 2, 8]; setup(kb, [q]); kb.read(); kb.click(1); kb.c('K 0'); r = kb.c('E 0 1'); ok(r == '91 26 58 91 29 58 91 2D 58', 'a chord moves and sounds as a whole', r); kb.c('U 0')
ok(kb.read()[443:447] == [42, 0, 2, 8], 'slide and condition untouched', kb.read()[443:447])
# pads
def click1(kb): kb.click(); return kb.c('T 320')
C4 = '0,125,160'
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(root=2, scale=1, oct=3)]); kb.read(); kb.click(1); cur = kb.read()
kb.click(); kb.c('T 200'); ok(kb.led() == [DIM] * 16, 'one click: still Steps while a second click may come'); kb.c('T 150'); L = kb.led()
ok([i for i in range(16) if L[i] == C4] == [2, 11, 12] and L[13] == '0,25,32', 'then Pads: the root keys lit, lowest note at the bottom left', L)
seqn = []
for i in range(16):
    k = (3 - i // 4) * 4 + i % 4; r = kb.c('K %d' % k); u = kb.c('U %d' % k); seqn.append(int(r.split()[1], 16)); assert r.split()[0] == '91' and r.split()[2] == '58' and u == '81 %s 00' % r.split()[1], (r, u)
ok(seqn == [50 + 12 * (i // 7) + [0, 2, 4, 5, 7, 9, 11][i % 7] for i in range(16)], '16 pads = D major from D3, rising', seqn)
kb.c('K 12'); kb.c('T 1000'); ok(kb.led()[12] == W, 'a held pad is white'); r = kb.c('K 14') + ' ' + kb.c('K 8'); ok(r == '91 36 58 91 39 58', 'a chord: no note is cut', r)
r = kb.c('U 12'); ok(r == '81 32 00', 'the note lasts as long as the pad', r); kb.c('U 14'); kb.c('U 8'); ok(kb.read() == cur, 'pads change nothing in the sequence')
r = kb.c('E 1 1'); ok(kb.led()[:5] == [C4] * 4 + [OFF] and kb.tap(12) == '91 32 7C 81 32 00', 'small right knob: velocity')
kb.c('E 0 1'); ok(kb.tap(12) == '91 3E 7C 81 3E 00' and kb.led()[:5] == [C4] * 4 + [OFF], 'small left knob: octave up')
kb.c('T 300'); ok(kb.views and kb.views[-1].split()[1:] == ['01', '00', '03'], 'the editor is told: Pads, bar 1, one octave up', kb.views[-3:])
kb.c('K 12'); kb.c('E 0 0'); r = kb.c('U 12'); ok(r == '81 3E 00', 'octave changed while a pad is held: the right note ends', r)
kb.c('T 1000'); r = kb.tap(15); click1(kb); r = kb.c('K 0'); kb.c('U 0'); ok(r == '91 37 7C', 'back to Steps: a new step takes the last pad played', r)
kb.c('T 500'); click1(kb); kb.tap(2); click1(kb); r = kb.c('K 1'); kb.c('U 1'); ok(r.endswith('91 4A 7C'), 'also two octaves up on the root', r)
kb.c('T 500'); kb.click(); kb.c('T 50'); r = kb.c('K 13'); ok(r == '91 34 7C', 'a key right after the click already plays as a pad', r); r = kb.c('U 13'); ok(r == '81 34 00', 'and ends', r)
kb.c('K 12'); r = kb.c('P 1') + kb.c('Q 1'); ok(r == '' and kb.led()[12] == W, 'no page change while a pad is held'); kb.c('U 12')
kb.click(); kb.c('T 80'); kb.click(); ok(kb.led() == [W] * 16, 'double click still saves'); kb.c('T 2000'); ok(kb.led()[12] == C4, 'and stays in Pads')
kb.c('S fa'); kb.c('P 2'); kb.c('K 3'); kb.c('U 3'); kb.c('Q 2'); r = kb.clocks(1); ok(any('91 37' in x for _, x in r), 'big knob held + key: the sequence plays, also in Pads', r); ok(kb.led()[15] == W, 'its notes light their pads', kb.led()); kb.c('T 400'); ok(kb.led()[12] == C4, 'and Pads stay'); kb.c('S fc')
kb.c('K 12'); d = kb.read(); d[4 + 1] = 3; r1 = kb.write(d); ok(r1 == 0 and kb.c('U 12') == '81 32 00', 'an edit from the configurator keeps the held pad')
kb.c('K 12')
for j in range(12): d[16 + (4 + 12 + j) * 6:22 + (4 + 12 + j) * 6] = [0, 20 + j, 127, 0, 0, 127]
for a in range(0, 2000, 32): n = min(32, 2000 - a); kb.sx(3, a & 127, a >> 7, n, *d[a:a + n])
r = kb.c('S ' + HDR + '04 f7'); ok('81 32 00' in r, 'page turned back into a control page: the held pad ends', r)
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(root=11, scale=4, oct=5)]); kb.click(1); click1(kb)
for _ in range(4): kb.c('E 0 1')
kb.c('T 1000'); r = kb.tap(3); ok(r == '' and kb.led()[3] == OFF, 'pads past the MIDI range are dark and silent', r)
kb.click(0); kb.click(1); ok(kb.led() == [DIM] * 16, 'the page always opens in Steps')
# root note on the big knob, in Pads (turned right = 'E 2 0')
q = rec(bars=2, scale=1); q[29] = 1; q[25 + 2] = 4; kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [q, rec('Other')]); kb.read(); kb.click(1); click1(kb); before = kb.read()
r = kb.c('E 2 0'); L = kb.led(); ok(r == '91 25 58' and L[1] == W and L[0] != OFF and L[3] == OFF and L[12] == OFF, 'big knob in Pads: root C# heard and shown', (r, L))
d = kb.read(); ok(d[441:445] == [1, 17, 5, 17] and d[:441] == before[:441] and d[445:] == before[445:], 'every bar moves, nothing else', d[441:445])
kb.c('T 1000'); ok(kb.tap(12) == '91 25 58 81 25 00', 'the pads follow'); ok('46 01' in kb.c('E 2 1') + kb.c('T 60'), 'and the editor is told')
r = kb.c('E 2 1'); d = kb.read(); ok(d[441:443] == [11, 1 | 1 << 3] and '91 23' in r, 'below C: B of the octave below', (r, d[441:445]))
for _ in range(80): kb.c('E 2 1')
d = kb.read(); ok(d[442] >> 3 == 0 and d[443] - d[441] == 4, 'stops at the bottom, the bars keep their distance', d[441:445])
kb.c('T 400'); kb.c('P 2'); kb.c('E 2 0'); kb.c('T 50'); kb.c('Q 2'); kb.c('E 2 0'); ok(kb.read() == d, 'a click that turns the knob changes nothing')
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.read(); kb.click(1); click1(kb); kb.c('P 2'); kb.c('T 1010'); kb.c('Q 2'); kb.c('E 2 0'); kb.c('T 110'); kb.c('E 2 0'); kb.c('E 2 0'); kb.c('E 0 1'); kb.c('E 1 0'); kb.c('T 1000')
ok(RED in kb.led() or '56,0,0' in kb.led(), 'still recording after the root, octave and velocity changed'); a = kb.tap(12); kb.c('P 2'); kb.c('T 1010'); kb.c('Q 2'); b = kb.tap(12); ok(a == b == '91 32 40 81 32 00', 'the changes made while recording stay in Pads', (a, b))
click1(kb); click1(kb); b = kb.tap(12); kb.click(1); kb.click(0); click1(kb); c = kb.tap(12); ok(a == b == c, 'also after Steps, and after another page', (a, b, c))
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.read(); kb.click(1); kb.c('P 2'); kb.c('T 1010'); kb.c('Q 2'); kb.c('T 110'); kb.c('S fa'); kb.clocks(1); kb.c('K 12'); kb.c('U 12'); kb.c('E 2 0'); r = kb.clocks(97); ok(any('91 25' in x for _, x in r), 'recorded notes follow the new root', r)
# recording
# octave of the whole sequence: big knob pressed and turned ('E 2 0' = up), in Steps and in Pads
def octs(kb): p = kb.read()[416:]; return [x >> 3 for x in p[26:25 + p[19] * 2:2]]
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(bars=2, oct=2)]); kb.read(); kb.click(1); kb.c('T 500'); kb.tap(0); kb.tap(4); kb.c('T 500'); base = kb.read()
kb.c('P 2'); kb.c('E 2 0'); ok(octs(kb) == [2, 2], 'pressed, one click of the knob: nothing yet (a push turns it a little)'); r = kb.c('E 2 0'); L = kb.led()
ok(octs(kb) == [3, 3] and r == '91 30 58' and L[:5] == [C4] * 4 + [OFF], 'the next one: all the bars an octave up, heard and shown', (r, L))
kb.c('E 2 1'); kb.c('E 2 1'); kb.c('T 1500'); kb.c('Q 2'); kb.c('E 2 1'); kb.c('T 1000'); ok(kb.read() == base and kb.led()[0] != W and kb.led()[1] == DIM, 'back down: same sequence, still in Steps, no recording after 1.5 s', kb.led())
kb.c('P 2'); [kb.c('E 2 0') for _ in range(9)]; kb.c('Q 2'); ok(octs(kb) == [5, 5], 'stops at the top'); kb.c('P 2'); [kb.c('E 2 1') for _ in range(9)]; kb.c('Q 2'); ok(octs(kb) == [0, 0], 'and at the bottom'); kb.c('P 2'); [kb.c('E 2 0') for _ in range(3)]; kb.c('Q 2'); kb.c('T 1000')
kb.c('P 2'); kb.c('K 3'); kb.c('U 3'); kb.c('Q 2'); kb.c('S fa'); r = kb.clocks(20); ok(any('91 24' in x for _, x in r), 'plays as set', r); r = kb.clocks(76)
kb.c('P 2'); a = kb.c('E 2 0') + kb.c('E 2 0'); kb.c('Q 2'); r = kb.clocks(97); s = [x for _, x in r]; ok('91' not in a and any('91 30' in x for x in s) and not any('91 24' in x for x in s), 'while it plays: an octave up from the next note', (a, s))
kb.c('T 400'); kb.c('P 2'); kb.c('Q 2'); kb.c('T 400'); kb.c('P 2'); kb.c('T 1100'); red = RED in kb.led() or '56,0,0' in kb.led(); kb.c('E 2 1'); kb.c('E 2 1'); kb.c('Q 2'); L = kb.led()
ok(red and RED not in L and '56,0,0' not in L and octs(kb) == [2, 2], 'Pads, held for 1 s then turned: the octave changes and the recording is taken back', L)
kb.c('T 400'); kb.c('P 2'); kb.c('T 1100'); kb.c('Q 2'); kb.c('T 400'); kb.c('P 2'); kb.c('E 2 0'); kb.c('E 2 0'); kb.c('T 1200'); kb.c('Q 2'); L = kb.led(); ok((RED in L or '56,0,0' in L) and octs(kb) == [3, 3], 'octave changed while recording: still recording', L)
kb.c('S fc'); kb.c('T 500')
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.read(); kb.click(1); kb.c('T 500'); kb.c('P 2'); kb.c('T 1100'); kb.c('E 2 0'); kb.c('E 2 0'); kb.c('Q 2'); kb.c('T 1000'); L = kb.led(); kb.c('S fa'); r = kb.clocks(30); ok(L == [DIM] * 16 and kb.led() == [DIM] * 16, 'from Steps, 1 s then turned: Steps again, and the sequence does not start', (L, kb.led()))
# Follow master: launch setting 16, on a page and on a key
def follow(kb, slot, l): kb.sx(1); o = 16 + slot * 6 + 3; kb.sx(3, o & 127, o >> 7, 1, l); return kb.sx(4)[5]
def ons(r): return [(i, x) for i, x in r if ' 24 58' in ' ' + x]
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.read(); kb.click(1); kb.c('T 500'); kb.tap(0); kb.c('T 500'); kb.read()
kb.c('S fa'); ok(not ons(kb.clocks(96)), 'without Follow master: the sequence waits for a tap'); kb.c('S fc')
ok(follow(kb, 16, 16) == 0, 'Follow master accepted on a page'); kb.click(0)
for n in range(2): a = kb.c('S fa'); r = kb.clocks(97); ok('91' not in a and [i for i, _ in ons(r)] == [0, 96], 'Start %d: plays from the first clock, on another page too' % (n + 1), r); r = kb.c('S fc'); ok(not ons(kb.clocks(30)), 'Stop ends it')
kb.c('S f2 08 00'); kb.c('S fb'); r = kb.clocks(60); ok([i for i, _ in ons(r)] == [48], 'Continue in the middle of a bar: starts at the next bar', r)
kb.click(1); kb.c('P 2'); kb.c('K 3'); kb.c('U 3'); kb.c('Q 2'); r = kb.clocks(200); ok(len(ons(r)) == 0, 'play / stop by hand still stops it, and it stays stopped', r)
kb.c('S fa'); r = kb.clocks(97); ok([i for i, _ in ons(r)] == [0, 96], 'a new Start without a Stop: starts again', r); kb.c('S fc')
follow(kb, 16, 16 | 4); kb.c('S fa'); r = kb.clocks(200); ok([i for i, _ in ons(r)] == [0], 'with Once: once for each Start', r); kb.c('S fc')
follow(kb, 16, 16 | 2); kb.c('S f2 04 00'); kb.c('S fb'); r = kb.clocks(30); ok([i for i, _ in ons(r)] == [0], 'with Now: Continue starts it at the first clock', r); kb.c('S fc')
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()], key4=0); kb.read(); kb.click(1); kb.c('T 500'); kb.tap(0); kb.c('T 500'); kb.read(); follow(kb, 4, 16); follow(kb, 16, 16); kb.c('S fa'); r = kb.clocks(20); ok(sum('91 24' in x or '95 24' in x for _, x in r) == 1, 'a key and a page with the same sequence: one playback', r); kb.c('S fc')
# muted steps: a tap keeps the notes; deleted with a small knob while held
GREY = '37,37,37'
def st0(kb, i=0): d = kb.read()[416:]; o = 25 + d[19] * 2 + i * 3; return tuple(d[o:o + 3])
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(bars=1)]); kb.read(); kb.click(1); kb.c('T 500'); hold2 = lambda: (kb.c('P 2'), kb.c('T 1010'), kb.c('Q 2'))
hold2(); kb.c('S fa'); kb.clocks(1); [kb.c('K %d' % k) for k in (12, 14, 8)]; [kb.c('U %d' % k) for k in (12, 14, 8)]; kb.clocks(5); click1(kb); was = st0(kb); kb.c('T 1000'); ok(was[0] == 0x15, 'a chord recorded on step 1', was)
kb.tap(0); L = kb.led(); m = st0(kb); r = kb.clocks(96); ok(m == (was[0], was[1] | 0x40, was[2]) and not any('91' in x for _, x in r), 'a tap mutes it: nothing sounds, the notes are kept', (m, r))
u = kb.tap(0); r = kb.clocks(96); ok(st0(kb) == was and '91' not in u and sum(x.count('91 ') for _, x in r) == 3, 'another tap brings the chord back, on its beat', (u, r))
kb.c('S fc'); kb.c('T 500'); kb.tap(0); kb.c('T 5'); g = kb.led()[0]; ok(g == GREY, 'muted: grey', g); u = kb.tap(0); ok(u.count('91 ') == 3, 'brought back while stopped: heard', u)
kb.tap(0); kb.click(); kb.click(); kb.c('T 2000'); kb.c('R'); kb.c('T 2000'); kb.sx(1); kb.led()[0] == GREY or kb.click(1); ok(kb.led()[0] == GREY and st0(kb) == (was[0], was[1] | 0x40, was[2]), 'saved and kept without power', st0(kb))
kb.c('K 0'); kb.c('T 400'); kb.c('E 1 1'); kb.c('U 0'); ok(st0(kb)[1] & 0x40 and st0(kb)[2] & 1, 'edited while muted: stays muted', st0(kb)); full = st0(kb)
kb.c('K 0'); a = kb.c('P 0'); kb.c('Q 0'); d = st0(kb); kb.c('P 1'); kb.c('Q 1'); b = st0(kb); kb.c('P 0'); kb.c('Q 0'); kb.c('U 0'); ok(d == (0, 0, 0) and b == full and st0(kb) == (0, 0, 0) and kb.led()[4] == DIM, 'held + small knob clicked: deleted, back, deleted; the page stays', (d, b, st0(kb)))
kb.c('T 500'); kb.c('K 0'); kb.c('P 0'); kb.c('Q 0'); kb.c('U 0'); ok(st0(kb) == (0, 0, 0), 'a step placed then deleted in one press'); kb.tap(0); kb.c('T 500'); kb.tap(0); ok(st0(kb)[1] & 0x40, 'muted again')
hold2(); kb.c('T 400'); kb.c('S fa'); kb.clocks(1); kb.c('K 13'); kb.c('U 13'); ok(st0(kb)[:2] == (2, 0), 'recording on a muted step replaces it', st0(kb)); kb.c('S fc')
def hold(kb): kb.c('P 2'); a = kb.c('T 1010'); return a + kb.c('Q 2')
def steps(kb, at=416): d = kb.read()[at:]; o = 25 + d[19] * 2; return {i: tuple(d[o + i * 3:o + i * 3 + 3]) for i in range(d[18] * d[19]) if d[o + i * 3] or d[o + i * 3 + 1]}
def play(kb, n, ev):
    """n clocks of 20 ms; ev = {time in ms: command}. Everything sent, with its time"""
    o = []
    for t in range(n * 20):
        if t % 20 == 0:
            x = kb.c('S f8')
            if x: o.append((t, x))
        for e in ev.get(t, []):
            x = kb.c(e)
            if x: o.append((t, x))
        x = kb.c('T 1')
        if x: o.append((t, x))
    return o
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(scale=1)]); kb.read(); kb.click(1)
kb.c('P 2'); kb.c('T 900'); L = kb.led(); kb.c('Q 2'); ok(L == [DIM] * 16, 'big knob held for less than 1 s: nothing'); kb.c('T 500'); ok(kb.led() == [DIM] * 16, 'and no click either')
hold(kb); L = {kb.led()[12] for _ in range(20) if kb.c('T 40') is not None}; ok(L == {RED, '56,0,0'}, 'held for 1 s: Pads, the root keys are red', L)
r = kb.tap(12); ok(r == '91 24 58 81 24 00' and steps(kb) == {}, 'clock stopped: the pads sound, nothing is recorded')
kb.c('S fa')
# steps are 120 ms: a little late on step 1, a little early on step 5 (480 ms), a chord on step 9 (960 ms)
o = play(kb, 96, {30: ['K 12'], 100: ['U 12'], 450: ['K 13'], 530: ['U 13'], 950: ['K 12'], 965: ['K 14'], 970: ['K 8'], 1100: ['U 12', 'U 14', 'U 8']})
ok(steps(kb) == {0: (1, 0, 0), 4: (2, 0, 0), 8: (21, 0, 0)}, 'the notes go to the nearest 16th, a chord on one step', steps(kb))
ons = [(t, x) for t, x in o if x.startswith('91')]; ok(len(ons) == 5, 'the first time each note is heard once', ons)
ok(kb.read()[416 + 14] & 8, 'the sequence becomes a chord sequence')
o = play(kb, 96, {455: ['K 12'], 520: ['U 12']}); ons = [x for t, x in o if x.startswith('91')]
ok(steps(kb)[4] == (3, 0, 0) and ''.join(ons).count('91') == 1 + 2 + 3 and '91 26 58' in ' '.join(ons), 'next pass: it plays back, and a new note adds to the step', (steps(kb), ons))
hold(kb); L = kb.led()[12]; ok(L == C4 or L == W, 'held again: recording stops, Pads stay', L); s0 = steps(kb); kb.clocks(5); kb.tap(9); ok(steps(kb) == s0, 'nothing more is recorded'); r = kb.clocks(96); ok(r, 'the sequence goes on')
hold(kb); kb.c('T 300'); click1(kb); L = kb.led(); click1(kb); L2 = kb.led(); ok(L[13] == DIM and L2[12] in (C4, W), 'one click while recording: Steps, and recording is off', (L, L2)); s0 = steps(kb); kb.c('S fc'); kb.c('T 5')
hold(kb); kb.c('S fa'); kb.clocks(4); kb.c('S fc'); kb.c('T 5'); ok(kb.led()[12] == C4, 'MIDI Stop ends the recording', kb.led())
# before the first bar
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(bars=2)]); kb.read(); kb.click(1); kb.c('S fa'); play(kb, 20, {}); hold(kb); o = play(kb, 90, {1480: ['K 12'], 1600: ['U 12']})
ok(steps(kb) == {0: (1, 0, 0)} and sum(x.count('91') for _, x in o) == 1, 'played just before the first bar: step 1', (steps(kb), o))
o = play(kb, 192, {1500: ['K 13'], 1600: ['U 13']}); ok(set(steps(kb)) - {0} and max(steps(kb)) < 32, 'any bar can be recorded', steps(kb))
o = play(kb, 200, {}); s1 = steps(kb); ok(sum(x.count('91') for _, x in o) >= len(s1), 'and all plays back')
# end of the loop: early for step 1 of the next pass
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.read(); kb.click(1); hold(kb); kb.c('S fa'); o = play(kb, 192, {1890: ['K 12'], 1960: ['U 12']})
ok(steps(kb) == {0: (1, 0, 0)} and sum(x.count('91') for _, x in o) == 1, 'just before the loop starts again: step 1, heard once', (steps(kb), [x for x in o if '91' in x[1]]))
# wide chords, exact pitch
for sc in range(6):
    kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec(scale=sc, root=3)]); kb.read(); kb.click(1); hold(kb); kb.c('S fa'); ks = [12, 10, 5] # places 0, 6, 9
    o = play(kb, 20, {5: ['K %d' % k for k in ks], 100: ['U %d' % k for k in ks]}); a = sorted(x.split()[1] for _, x in o if x.startswith('91')); kb.click(); kb.c('T 320')
    o = play(kb, 96, {}); b = sorted(y.split()[0] for _, x in o for y in x.split('91 ')[1:]); ok(a == b and len(a) == 3, 'scale %d: a chord wider than an octave plays back as played' % sc, (a, b))
kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [rec()]); kb.read(); kb.click(1); hold(kb); kb.c('S fa'); kb.c('E 1 1'); play(kb, 4, {5: ['K 12'], 40: ['U 12']}); ok(steps(kb)[0] == (1, 0, 1), 'the velocity is recorded', steps(kb))
# swing: step 2 is late by 12 sub-ticks of 24 at 75 %
q = rec(); q[20] = 75; kb = Kb(); kb.c('T 2000'); kb.sx(1); setup(kb, [q]); kb.read(); kb.click(1); hold(kb); kb.c('S fa'); play(kb, 20, {150: ['K 12'], 200: ['U 12']}); ok(list(steps(kb)) == [1], 'with swing: nearest to where the step really plays', steps(kb))
# random use: the settings must stay valid and keep the other sequences
for seed in range(6):
    R = random.Random(seed); kb = Kb(); kb.c('T 2000'); kb.sx(1); recs = [rec('A', bars=2, scale=seed), rec('P', cond=seed % 2 == 1, chord=seed > 2, scale=seed), rec('Z', bars=3)]; assert setup(kb, recs, key4=1, seq=1) == 0; kb.c('S fa'); down = set(); on = {}
    def note(x):
        b = x.split(); i = 0
        while i < len(b):
            v = int(b[i], 16)
            if v == 0xF0: i = b.index('F7', i) + 1; continue
            if v >> 4 == 9: on[(v & 15, b[i + 1])] = 1
            if v >> 4 == 8: on.pop((v & 15, b[i + 1]), None)
            i += 2 if v >> 4 in (12, 13) else 3
    kb.read(); good = True
    for i in range(4000):
        t = R.random()
        if t < .3: note(kb.c('S f8'))
        elif t < .5:
            k = R.randint(0, 15); note(kb.c(('U %d' if k in down else 'K %d') % k)); down ^= {k}
        elif t < .56: k = R.choice([0, 1, 2, 2, 2]); note(kb.c('P %d' % k)); note(kb.c('T %d' % R.choice([5, 5, 100, 1010]))); note(kb.c('Q %d' % k)); note(kb.c('T %d' % R.choice([1, 350])))
        elif t < .8: note(kb.c('E %d %d' % (R.randint(0, 2), R.randint(0, 1))))
        elif t < .98: note(kb.c('T %d' % R.choice([1, 20, 20, 250])))
        else: kb.led()
        if i % 400 == 399:
            d = kb.read(); p = d[416:]; z = p[0] | p[1] << 7; o = z; o += p[o] | p[o + 1] << 7
            good &= p[:z] == recs[0] and p[o:o + len(recs[2])] == recs[2] and kb.write(d) == 0
    for k in down: note(kb.c('U %d' % k))
    note(kb.c('S fc')); note(kb.c('T 500')); ok(good and not on, 'random use %d: settings valid, other sequences intact, no stuck note' % seed, (good, on))
print('PAGE OK' if not fails else '%d FAILED' % fails); sys.exit(bool(fails))
