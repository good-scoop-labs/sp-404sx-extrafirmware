"""The add-on host's test files, and sessions with them in 404Next's emulator (github.com/jeromeboivin/404next, `script`
command; not part of this repository). Needs the SH toolchain on PATH.

usage: python3 src/tests/emu_addon.py OUT                          # only make the files, for the hardware checklist
       python3 src/tests/emu_addon.py OUT --emu EMULATOR FIRMWARE  # and run the sessions on an ADDON=1 build
OUT gets GOOD/ (EXAMPLE.BIN: SHIFT + RESAMPLE, EXSUB.BIN: SHIFT + SUB PAD), SAME/ (two with RESAMPLE), SPEED/ and NORM/ (addons/) and BROKEN/ (files
the host must pass over, and one good one): each the content of a card's /EXTRA folder."""
import argparse, concurrent.futures, json, os, shutil, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
sys.path[:0] = [os.path.join(ROOT, 'sdk'), os.path.join(ROOT, 'src', 'tools')]
import addon_pack as ap, addonmap, build


def summed(f):
    """The file with its sum made right again."""
    f = f[:8] + bytes(4) + f[12:]
    return f[:8] + struct.pack('>I', -sum(struct.unpack(f'>{len(f) // 4}I', f)) & 0xFFFFFFFF) + f[12:]


def files():
    m = json.loads(json.dumps(build.addon_map()))
    ex = os.path.join(ROOT, 'sdk', 'example', 'example.c')
    rsm, sub = ap.pack([ex], m)[0], ap.pack([ex], m, ('EX_BUTTON=0',))[0]
    bit = bytearray(rsm); bit[100] ^= 1
    speed = ap.pack([os.path.join(ROOT, 'addons', 'speed', 'speed.c')], m)[0]
    norm = ap.pack([os.path.join(ROOT, 'addons', 'norm', 'norm.c')], m)[0]
    return {'SPEED': {'SPEED.BIN': speed}, 'NORM': {'NORM.BIN': norm},
            'GOOD': {'EXAMPLE.BIN': rsm, 'EXSUB.BIN': sub},
            'SAME': {'EXAMPLE.BIN': rsm, 'EXAMPLE2.BIN': rsm},
            'BROKEN': {'BADSUM.BIN': bytes(bit), 'SHORT.BIN': rsm[:-100], 'MAJOR.BIN': summed(rsm[:12] + b'\x09' + rsm[13:]),
                       'MINOR.BIN': summed(rsm[:13] + b'\x09' + rsm[14:]), 'HEADER.BIN': rsm[:20], 'EMPTY.BIN': b'',
                       'NOTES.TXT': b'This is a text file, not an add-on.\n' * 20, 'EXSUB.BIN': sub}}


def shift(b): return [('hold', 'FUNC'), ('tap', b), ('release', 'FUNC')]
def shown(t, s='2s'): return [('until_display', t, s)]
READY = shown('---', '6s') + [('wait', '600ms')]
IMPORT = shift('3') + [('tap', '1'), ('tap', 'REC'), ('until_empty', '/ROLAND/IMPORT', '10s'), ('wait', '1s')]   # the tone on pad A1
PLAY1 = [('capture', True), ('hold', '1'), ('release', '1'), ('wait', '600ms'), ('expect_plays', 'tone')]
MIDI1 = [('capture', True), ('midi', [0x90, 47, 100]), ('wait', '600ms'), ('midi', [0x80, 47, 0])]
RSM, SUB = 'RESAMPLE', 'SUB PAD'
OPEN = shift(RSM) + shown('Err')                           # (no /LIBRARY folder on the card: the example says ERR)
CLOSED = shown('120') + [('expect_dark', [RSM, SUB])]      # (pad A1 has the tone: the play page shows its tempo)
# NORM: sounds put on the pads as a computer would; peaks 2000 (24 dB below full scale), 16400 (6), 32700 (0)
SOUNDS = '''[sounds.soft]
tone = 330.0
seconds = 4.0
stereo = true
[sounds.half]
tone = 330.0
seconds = 0.5
amplitude = 16400
[sounds.aiff]
tone = 330.0
seconds = 1.0
stereo = true
amplitude = 16400
aiff = true
[sounds.full]
tone = 330.0
seconds = 0.5
amplitude = 32700
[pads]
A1 = "soft"
A2 = "half"
A3 = "aiff"
A4 = "full"
'''
def norm(pad, shows): return [('tap', pad), ('wait', '300ms'), ('tap', pad), ('wait', '300ms')] + shift(RSM) + shown(shows, '20s') + [('expect_steady', RSM), ('expect_dark' if shows == 'G 0' else 'expect_blinking', 'REC')]
CANCEL = [('tap', 'CANCEL'), ('wait', '300ms'), ('expect_dark', RSM)]
def same(pad, sound): return [('expect_sample', pad, None, sound)]
# name: (the folder in /EXTRA or None, held at power-on, the steps after the play page is there, sounds and pads)
SESSIONS = {
    'example': ('GOOD', [], IMPORT + OPEN + [('expect_blinking', [RSM, '1'])] +
                [('capture', True), ('tap', '1'), ('tap', '2'), ('wait', '600ms'), ('expect_silence', True)] +
                MIDI1 + [('expect_silence', True), ('tap', 'CANCEL')] + CLOSED + PLAY1 +
                OPEN + shift(RSM) + CLOSED + PLAY1),
    'two buttons': ('GOOD', [], IMPORT + OPEN + shift(SUB) + [('wait', '600ms'), ('expect_blinking', [SUB]), ('expect_dark', RSM)] +
                    [('capture', True)] + shift(SUB) + [('wait', '600ms'), ('expect_silence', True)] + CLOSED + PLAY1),
    # the last pad has a sample: SHIFT + SUB PAD opens the add-on without playing it (the host has no case for that note)
    'sub pad makes no note': ('GOOD', [], IMPORT + PLAY1 + [('capture', True)] + shift(SUB) + [('wait', '600ms'), ('expect_blinking', [SUB]),
                              ('expect_silence', True), ('tap', 'CANCEL')] + CLOSED + PLAY1),
    'same button': ('SAME', [], IMPORT + OPEN + shift(RSM) + shown('Err') + [('expect_blinking', [RSM])] + shift(RSM) + CLOSED),
    'open and close 20 times': ('GOOD', [], IMPORT + (OPEN + [('tap', 'CANCEL')] + shown('120')) * 20 + CLOSED + PLAY1),
    'broken files': ('BROKEN', [], IMPORT + shift(SUB) + shown('Err') + [('expect_blinking', [SUB]), ('tap', 'CANCEL')] + CLOSED + PLAY1),
    'sub pad at power-on': ('GOOD', [SUB], IMPORT + PLAY1 + [('capture', True)] + shift(SUB) + [('wait', '600ms'), ('expect_silence', True), ('expect_dark', [RSM, SUB])]),
    'no folder': (None, [], IMPORT + PLAY1 + [('capture', True)] + shift(SUB) + [('wait', '600ms'), ('expect_silence', True), ('expect_dark', [RSM, SUB])]),
    'card pulled while open': ('GOOD', [], OPEN + [('remove_card', True), ('wait', '1s'), ('tap', 'CANCEL'), ('wait', '1s'),
                               ('insert_card', 'removed'), ('power_cycle', True)] + READY + OPEN),
    'speed test': ('SPEED', [], IMPORT + PLAY1 + shift(RSM) + shown('P 4', '40s') + [('expect_steady', RSM)] + shown('P 8', '8s') +
                   shown('P16', '8s') + shown('P32', '8s') + [('tap', 'CANCEL')] + CLOSED + PLAY1),
    'norm measures': ('NORM', [], norm('1', 'G24') + CANCEL + norm('2', 'G 6') + CANCEL + norm('3', 'G 6') + shift(RSM) + [('wait', '300ms'), ('expect_dark', RSM)] +
                      norm('4', 'G 0') + [('capture', True), ('tap', '2'), ('wait', '1s'), ('expect_plays', 'half')] + CANCEL +       # (the pads play at the result)
                      [('wait', '1s')] + same('A1', 'soft') + same('A2', 'half') + same('A3', 'aiff') + same('A4', 'full'), SOUNDS),
    'norm: cancel, card pulled': ('NORM', [], [('tap', '1'), ('wait', '200ms'), ('tap', '1')] + (shift(RSM) + [('tap', 'CANCEL')]) * 5 + [('wait', '300ms'), ('expect_dark', RSM)] +
                      norm('1', 'G24') + CANCEL + shift(RSM) + [('remove_card', True), ('wait', '2s'), ('tap', 'CANCEL'), ('wait', '500ms'),
                      ('insert_card', 'removed'), ('power_cycle', True)] + READY + norm('2', 'G 6'), SOUNDS),
    'norm: nothing there': ('NORM', [], shift(RSM) + shown('---', '3s') + [('expect_steady', RSM)] + CANCEL, '[sounds.tone]\ntone = 330.0\nseconds = 0.5\n'),
    'power cycles': ('GOOD', [], (OPEN + [('power_cycle', True)] + READY) * 5 + OPEN),
}


def toml(name, folder, held, steps, sounds, names):
    q = json.dumps
    out = [f'name = {q(name)}', f'held = {q(held)}', *([sounds] if sounds else ['[sounds.tone]', 'tone = 330.0', 'seconds = 0.5',
           '[files]', '"/ROLAND/IMPORT/TONE.WAV" = "tone"']), '[build_files]']
    out += [f'"/EXTRA/{n}" = {q(folder + "/" + n)}' for n in names]
    for s in READY + steps:
        out += ['[[step]]', f'{s[0]} = {q(s[1])}'] + ([f'within = {q(s[2])}'] if len(s) == 3 else [f'holds = {q(s[3])}'] if len(s) > 3 else [])
    return '\n'.join(out) + '\n'


def main():
    p = argparse.ArgumentParser()
    p.add_argument('out')
    p.add_argument('--emu', nargs=2, metavar=('EMULATOR', 'FIRMWARE'))
    p.add_argument('--only')
    a = p.parse_args()
    fs = files()
    for d, c in fs.items():
        os.makedirs(os.path.join(a.out, d), exist_ok=True)
        for n, b in c.items():
            with open(os.path.join(a.out, d, n), 'wb') as f: f.write(b)
    print('wrote', ', '.join(f'{a.out}/{d} ({len(c)})' for d, c in fs.items()))
    if not a.emu: return
    fw = os.path.join(a.out, 'sp404sx_up.bin')
    shutil.copyfile(a.emu[1], fw)

    def run(item):
        name, (folder, held, steps, *sounds) = item
        t = os.path.join(a.out, name.replace(' ', '-').replace(':', '').replace(',', '') + '.toml')
        with open(t, 'w') as f: f.write(toml(name, folder, held, steps, ''.join(sounds), fs.get(folder, ())))
        r = subprocess.run([a.emu[0], 'script', fw, t], capture_output=True, text=True)
        return name, r.returncode, (r.stdout + r.stderr).strip()[-600:]
    todo = [s for s in SESSIONS.items() if not a.only or s[0].startswith(a.only)]
    with concurrent.futures.ThreadPoolExecutor(4) as ex: res = list(ex.map(run, todo))
    for name, rc, text in res: print('ok  ' if not rc else 'FAIL', name, '' if not rc else '\n' + text)
    sys.exit(any(rc for _, rc, _ in res))


main()
