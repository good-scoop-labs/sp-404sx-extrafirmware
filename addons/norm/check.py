#!/usr/bin/env python3
"""What NORM should show for every pad of a card, and whether a copy it made is right, worked out on a computer. Reads only.

usage: python3 addons/norm/check.py /Volumes/CARD           what it should show, pad by pad
       python3 addons/norm/check.py /Volumes/CARD A1 A5     A5 is NORM's copy of A1: compares every sample and the settings
       python3 addons/norm/check.py /Volumes/CARD A1 BACKUP A1 was replaced: compares it with A1 in the folder BACKUP
(the card, or a folder with a copy of its ROLAND folder)"""
import array, os, struct, sys

def span(entry):
    """The bytes of the file that NORM measures (whole frames between the points), or None."""
    _, size, start, end = struct.unpack('>4I', entry[:16])
    frame = 2 * entry[22]
    if frame not in (2, 4): return None
    end = min(end, size)
    if end <= max(start, 512): return None
    lo = 512 + (max(start, 512) - 512) // frame * frame
    hi = 512 + -(-(end - 512) // frame) * frame
    if hi > size: hi -= frame
    return (lo, hi) if hi > lo else None

def samples(entry, data, lo, hi):
    a = array.array('h', data[lo:hi])
    if (sys.byteorder == 'little') != bool(entry[21]): a.byteswap()
    return a

def shows(entry, data):
    """entry: the pad's 32 bytes of PAD_INFO.BIN; data: its file. The three characters."""
    s = span(entry)
    if not s: return '---'
    if len(data) < s[1]: return 'Err'
    a = samples(entry, data, *s)
    peak = max(max(a), -min(a))
    if not peak: return '---'
    n = 0
    while n < 99 and 32767 ** 20 >= peak ** 20 * 10 ** (n + 1): n += 1        # 20 log10(32767 / peak) >= n + 1, exactly
    return f'G{n:2d}'

NAMES = ['mark', 'length', 'start', 'end', 'level', 'lo-fi', 'loop', 'gate', 'reverse', 'WAV / AIFF', 'channels', 'sync', 'original BPM', 'BPM']
def copied(a, fa, b, fb):
    """What is wrong with NORM's copy: a, fa the source's entry and file; b, fb the copy's. An empty list: nothing."""
    va, vb = (struct.unpack('>4I8B2I', x) for x in (a, b))
    wrong = [f'{n}: {y}, the source has {x}' for n, x, y in zip(NAMES, va, vb) if x != y]
    m = samples(a, fa, *span(a))
    peak = max(max(m), -min(m))
    gain = (32767 << 15) // peak
    x = samples(a, fa, 512, 512 + (va[1] - 512) // (2 * a[22]) * 2 * a[22])
    y = samples(b, fb, 512, vb[1])
    if len(x) != len(y): return wrong + [f'{len(y)} samples, the source has {len(x)}']
    bad = [i for i, (s, t) in enumerate(zip(x, y)) if t != (max(-peak, min(peak, s)) * gain + 16384) >> 15]
    if bad: wrong.append(f'{len(bad)} of {len(x)} samples differ from the source times the gain; the first is number {bad[0]}')
    return wrong

def main():
    if len(sys.argv) not in (2, 4): sys.exit(__doc__)
    def pad(i, card=sys.argv[1]):
        d = os.path.join(card, 'ROLAND', 'SP-404SX', 'SMPL')
        with open(os.path.join(d, 'PAD_INFO.BIN'), 'rb') as f: f.seek(32 * i); e = f.read(32)
        f = os.path.join(d, f'{"ABCDEFGHIJ"[i // 12]}00000{i % 12 + 1:02d}.{"WAV" if e[21] else "AIF"}')
        return e, open(f, 'rb').read() if os.path.exists(f) else None
    if len(sys.argv) == 4:
        number = lambda t: 'ABCDEFGHIJ'.index(t[0].upper()) * 12 + int(t[1:]) - 1
        old = os.path.isdir(os.path.join(sys.argv[3], 'ROLAND'))
        a = pad(number(sys.argv[2]), sys.argv[3 if old else 1])
        b = pad(number(sys.argv[2 if old else 3]))
        for t, (_, f) in zip((sys.argv[2] + ' (before)', 'the louder one'), (a, b)):
            if f is None: sys.exit(f'{t}: no sample there')
        wrong = copied(*a, *b)
        for w in wrong: print(w)
        if not wrong: print(f'{sys.argv[2 if old else 3]} is right: every sample is the one before times the gain, and the settings are the same')
        sys.exit(bool(wrong))
    for i in range(120):
        e, f = pad(i)
        if f is not None: print(f'{"ABCDEFGHIJ"[i // 12]}{i % 12 + 1:<2d}  {shows(e, f)}')

if __name__ == '__main__': main()
