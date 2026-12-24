"""NORM's copy (addons/norm) in 404Next's emulator, with the whole card compared before and after. Needs the SH toolchain on
PATH and an emulator with the step `save_card` and EMU_CARD_MB (a local patch, see DEV_NOTES).

usage: python3 src/tests/emu_norm.py OUT EMULATOR FIRMWARE [--only PREFIX]      FIRMWARE: an ADDON=1 build"""
import argparse, concurrent.futures, json, os, shutil, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
sys.path[:0] = [os.path.join(ROOT, 'sdk'), os.path.join(ROOT, 'src', 'tools'), os.path.join(ROOT, 'addons', 'norm')]
import addon_pack as ap, addonmap, build, check
SMPL = '/ROLAND/SP-404SX/SMPL/'
INFO = SMPL + 'PAD_INFO.BIN'
TEMPS = ('/ROLAND/IMPORT/XNORM.WAV', '/ROLAND/IMPORT/XNORM.AIF')


def card(path):
    """Every file of a card's image, {path: bytes}, and the number of lost clusters. FAT16 or FAT32, short names."""
    with open(path, 'rb') as f: d = f.read()
    p = struct.unpack_from('<I', d, 446 + 8)[0] * 512
    res, nfat, nroot = struct.unpack_from('<HBH', d, p + 14)
    f16, f32 = struct.unpack_from('<H', d, p + 22)[0], struct.unpack_from('<I', d, p + 36)[0]
    fat, wide, cl = p + res * 512, not f16, d[p + 13] * 512
    rootdir = fat + nfat * (f16 or f32) * 512
    data = rootdir + nroot * 32
    total = struct.unpack_from('<H', d, p + 19)[0] or struct.unpack_from('<I', d, p + 32)[0]
    count = (p + total * 512 - data) // cl
    table = [x & 0xFFFFFFF for x in struct.unpack_from(f'<{count + 2}I', d, fat)] if wide else struct.unpack_from(f'<{count + 2}H', d, fat)
    used, files = set(), {}

    def chain(c):
        out = []
        while 2 <= c < count + 2:
            assert c not in used, f'cluster {c} is used twice'
            used.add(c)
            out.append(d[data + (c - 2) * cl:data + (c - 1) * cl])
            c = table[c]
        return b''.join(out)

    def walk(raw, at):
        for i in range(0, len(raw), 32):
            e = raw[i:i + 32]
            if not e[0]: break
            if e[0] in (0xE5, 46) or e[11] & 8: continue
            n = at + (e[:8].decode('latin1').strip() + '.' + e[8:11].decode('latin1').strip()).rstrip('.')
            body = chain(struct.unpack_from('<H', e, 20)[0] << 16 | struct.unpack_from('<H', e, 26)[0])
            size = struct.unpack_from('<I', e, 28)[0]
            if e[11] & 16:
                files[n + '/'] = b''
                walk(body, n + '/')
            else:
                assert len(body) >= size, n + ' is cut short'
                files[n] = body[:size]
    walk(chain(struct.unpack_from('<I', d, p + 44)[0]) if wide else d[rootdir:data], '/')
    return files, sum(1 for c in range(2, count + 2) if table[c] and c not in used)


def pad(t): return 'ABCDEFGHIJ'.index(t[0]) * 12 + int(t[1:]) - 1
def entry(files, t): return files[INFO][32 * pad(t):32 * pad(t) + 32]
def smpl(files, t): return f'{SMPL}{t[0]}00000{int(t[1:]):02d}.{"WAV" if entry(files, t)[21] else "AIF"}'


def differences(a, b, new=()):
    """What changed between two cards, apart from the pads in `new`."""
    mine, pads = [smpl(b, t) for t in new], [pad(t) for t in new]
    out = [f'{n}: {"gone" if n not in b else "new" if n not in a else "changed"}' for n in sorted(a.keys() | b.keys())
           if a.get(n) != b.get(n) and n not in (INFO, '/ROLAND/IMPORT/TONE.WAV') and n not in mine and
           # our firmware writes its speeds once a pad has a new sample, after a plain import too: all of them still 0
           not (n == SMPL + 'VARISPD.BIN' and n not in a and b[n][:4] == b'VSP1' and not any(b[n][4::2]))]
    x, y = a[INFO], b[INFO]
    return out + [f'PAD_INFO: pad {i}' for i in range(len(x) // 32) if x[32 * i:32 * i + 32] != y[32 * i:32 * i + 32] and i not in pads]


# ---- the sessions: steps as in emu_addon.py; ('save', NAME) writes the card as it is then
def wait(t): return [('wait', t)]
def tap(*b): return [x for k in b for x in (('tap', k), ('wait', '200ms'))]
def shift(b): return [('hold', 'FUNC'), ('tap', b), ('release', 'FUNC')]
def shown(t, s='30s'): return [('until_display', t, s)]
def save(n): return wait('2s') + [('save', n)]                     # (the auto-save writes about 1 s after a change)
RSM, REC, CANCEL = 'RESAMPLE', 'REC', 'CANCEL'
READY = shown('---', '6s') + wait('600ms')
DARK = [('expect_dark', [RSM, REC])]
CYCLE = [('power_cycle', True)] + READY
GO = [('tap', REC)]
CLOSED = [('until_empty', '/ROLAND/IMPORT', '60s')] + wait('2s') + DARK
END = save('after') + CYCLE + save('cycled')
START = save('before')
def norm(p, shows): return tap(p, p) + shift(RSM) + shown(shows) + [('expect_steady', RSM), ('expect_dark', REC)]
def choose(p, shows): return tap(p) + shown(shows) + [('expect_blinking', REC)]


def sounds(**k):
    out = []
    for n, v in k.items(): out += [f'[sounds.{n}]', *(f'{a} = {json.dumps(b)}' for a, b in v.items())]
    return '\n'.join(out) + '\n'
SND = sounds(soft=dict(tone=330.0, seconds=4.0, stereo=True), half=dict(tone=330.0, seconds=0.5, amplitude=16400),
             aiff=dict(tone=440.0, seconds=1.0, stereo=True, amplitude=16400, aiff=True), mono=dict(tone=500.0, seconds=0.7, amplitude=5000, aiff=True),
             full=dict(tone=330.0, seconds=0.5, amplitude=32700), long=dict(tone=700.0, seconds=40.0, stereo=True, amplitude=8000)) + \
      '[pads]\nA1 = "soft"\nA2 = "half"\nA3 = "aiff"\nA4 = "mono"\nA6 = "full"\nA7 = "long"\n'
LONG = norm('7', 'G12') + choose('5', 'A 5') + GO
PATTERN = tap('PATTERN SELECT', REC, '1') + GO + shown(' 1.1', '6s') + tap('2') + wait('500ms') + tap(CANCEL) + shown('Ptn', '3s') + wait('300ms') + \
    tap('1', 'PATTERN SELECT') + wait('300ms')                     # recorded; it plays, and we are back at the samples
TONE = '[files]\n"/ROLAND/IMPORT/TONE.WAV" = "half"'                # (for the control: what a plain import changes on the card)
# name: (steps, [(copy, its source)], the saves that must equal "before", what may be on the card in "left", (the card's MB, how many are taken))
S = {
    'copy: WAV stereo, settings changed': (tap('1', 'LOOP', 'REVERSE', 'LO-FI') + START + norm('1', 'G24') + choose('5', 'A 5') + GO + CLOSED + END, [('A5', 'A1')], [], ()),
    'copy: WAV mono, bank B': (START + norm('2', 'G 6') + tap('BANK B/G') + choose('12', 'b12') + GO + CLOSED + END, [('B12', 'A2')], [], ()),
    'copy: AIFF stereo': (START + norm('3', 'G 6') + choose('8', 'A 8') + GO + CLOSED + END, [('A8', 'A3')], [], ()),
    'copy: AIFF mono, then another': (START + norm('4', 'G16') + choose('9', 'A 9') + GO + CLOSED + norm('2', 'G 6') + choose('10', 'A10') + GO + CLOSED + END,
                                      [('A9', 'A4'), ('A10', 'A2')], [], ()),
    'copy: 40 s': (START + LONG + CLOSED + END, [('A5', 'A7')], [], ()),
    'copy: it is the current pad': (START + norm('2', 'G 6') + choose('5', 'A 5') + GO + CLOSED + shift(RSM) + shown('G 0') + GO + wait('1s') + tap(CANCEL) + END,
                                    [('A5', 'A2')], [], ()),
    'none: full level, CANCEL': (START + norm('6', 'G 0') + tap('5') + GO + wait('500ms') + shown('G 0') + tap(CANCEL) + norm('2', 'G 6') + choose('5', 'A 5') +
                                 tap(CANCEL) + shown('G 6') + tap(CANCEL) + DARK + save('after'), [], ['after'], ()),
    'none: CANCEL while it writes': (START + (LONG + wait('60ms') + tap(CANCEL) + shown('A 5') + tap(CANCEL, CANCEL) + DARK) * 3 + save('after'), [], ['after'], ()),
    'none: card pulled while it writes': (START + LONG + wait('100ms') + [('remove_card', True)] + shown('EJC', '3s') + tap(CANCEL, CANCEL, CANCEL) + [('insert_card', 'removed')] + CYCLE +
                                          save('left') + norm('2', 'G 6') + tap(CANCEL) + save('after'), [], ['after'], TEMPS),
    'none: power off while it writes': (START + LONG + wait('100ms') + CYCLE + save('left') + norm('2', 'G 6') + tap(CANCEL) + save('after'), [], ['after'], TEMPS),
    'none: the card is full': (START + LONG + shown('FUL') + shown('A 5') + tap(CANCEL, CANCEL) + DARK + save('after'), [], ['after'], (), (128, 115)),
    'none: full while Roland imports': (START + LONG + shown('FUL') + shown('A 5') + tap(CANCEL, CANCEL) + DARK + save('after'), [], ['after'], (), (128, 110)),
    # (Roland's import leaves its unfinished file; the pad stays empty, and the next copy to it is right)
    'copy: after the card was pulled while it imports': (START + LONG + shown('A 5') + wait('50ms') + [('remove_card', True)] + shown('FUL') + wait('2s') +
        tap(CANCEL, CANCEL, CANCEL) + [('insert_card', 'removed')] + CYCLE + save('left') + norm('2', 'G 6') + choose('5', 'A 5') + GO + CLOSED + END,
        [('A5', 'A2')], [], TEMPS + (SMPL + 'A0000005.WAV',)),
    'none: a pattern plays': (PATTERN + START + norm('2', 'G 6') + choose('5', 'A 5') + GO + shown('Ptn', '1s') + shown('A 5', '3s') + tap(CANCEL, CANCEL) + DARK + save('after'),
                              [], ['after'], ()),
    'copy: a protected bank says Prt': (tap('BANK B/G') + shift('REMAIN') + wait('300ms') + GO + wait('1s') + tap('BANK A/F') + START + norm('2', 'G 6') + tap('BANK B/G') +
                                        shown('Prt', '1s') + wait('2s') + tap('5') + shown('Prt', '1s') + tap('BANK C/H') + choose('5', 'C 5') + GO + CLOSED + END, [('C5', 'A2')], [], ()),
    'control, an import of Roland': (START + shift('3') + tap('5', REC) + CLOSED + END, [('A5', None)], [], ()),
}


def toml(d, name, steps, names):
    q = json.dumps
    out = [f'name = {q(name)}', SND, TONE if name.startswith('control') else '', '[build_files]'] + [f'{q(k)} = {q(v)}' for k, v in names.items()]
    for s in READY + steps:
        k, v = ('save_card', os.path.join(d, s[1] + '.img')) if s[0] == 'save' else s[:2]
        out += ['[[step]]', f'{k} = {q(v)}'] + ([f'within = {q(s[2])}'] if len(s) == 3 else [])
    return '\n'.join(out) + '\n'


def judge(d, steps, copies, equal, left):
    bad, cards = [], {}
    for n in [s[1] for s in steps if s[0] == 'save']:
        f = os.path.join(d, n + '.img')
        cards[n], lost = card(f)
        os.remove(f)
        if lost: (print if left else bad.append)(f'{os.path.basename(d)}, {n}: {lost} lost clusters')
    a = cards['before']
    for n in equal: bad += [f'{n}: {x}' for x in differences(a, cards[n])]
    if 'left' in cards: bad += [f'left: {x}' for x in differences(a, cards['left']) if x.split(':')[0] not in left]
    for n in ('after', 'cycled') if copies else ():
        b = cards[n]
        bad += [f'{n}: {x}' for x in differences(a, b, [c for c, _ in copies])]
        for c, s in copies if copies[0][1] else (): bad += [f'{n}: {c}: {x}' for x in check.copied(entry(a, s), a[smpl(a, s)], entry(b, c), b[smpl(b, c)])]
    return bad


def main():
    p = argparse.ArgumentParser()
    p.add_argument('out')
    p.add_argument('emulator')
    p.add_argument('firmware')
    p.add_argument('--only', default='')
    a = p.parse_args()
    out = os.path.abspath(a.out)
    norm_bin = ap.pack([os.path.join(ROOT, 'addons', 'norm', 'norm.c')], json.loads(json.dumps(build.addon_map())))[0]

    def run(item):
        name, (steps, copies, equal, left, *mb) = item
        d = os.path.join(out, ''.join(c if c.isalnum() else '-' for c in name))
        os.makedirs(d, exist_ok=True)
        fw = os.path.join(d, 'sp404sx_up.bin')
        shutil.copyfile(a.firmware, fw)
        names, env = {'/EXTRA/NORM.BIN': 'NORM.BIN'}, dict(os.environ)
        with open(os.path.join(d, 'NORM.BIN'), 'wb') as f: f.write(norm_bin)
        if mb:                                                     # all but a few MB of the card taken
            env['EMU_CARD_MB'] = str(mb[0][0])
            names['/FILLER.BIN'] = 'FILLER.BIN'
            with open(os.path.join(d, 'FILLER.BIN'), 'wb') as f: f.write(bytes(mb[0][1] << 20))
        t = os.path.join(d, 'session.toml')
        with open(t, 'w') as f: f.write(toml(d, name, steps, names))
        r = subprocess.run([os.path.abspath(a.emulator), 'script', fw, t], capture_output=True, text=True, env=env)
        if r.returncode: return name, [(r.stdout + r.stderr).strip()[-500:]]
        try: return name, judge(d, steps, copies, equal, left)
        except (AssertionError, KeyError, ValueError) as e: return name, [repr(e)]
    with concurrent.futures.ThreadPoolExecutor(4) as ex: res = list(ex.map(run, [s for s in S.items() if s[0].startswith(a.only)]))
    for name, bad in res: print('ok  ' if not bad else 'FAIL', name, *('\n     ' + b for b in bad[:8]))
    sys.exit(any(b for _, b in res))


if __name__ == '__main__': main()
