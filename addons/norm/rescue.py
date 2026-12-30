#!/usr/bin/env python3
"""The power went off while a pad was being replaced: gets the old sample back from the .TMP file Roland's import left.
Reads the card only; writes ordinary WAV files (rescued_A7.wav for pad A7) into the folder you are in.

usage: python3 addons/norm/rescue.py /Volumes/CARD
Then copy them into ROLAND/IMPORT on the card and import them as any file; the pad's settings have to be set again."""
import array, os, struct, sys, wave

def audio(data):
    """A pad file's channels and audio as a WAV has it. A pad file has a 512-byte header and 16-bit audio; one that came from an
    AIFF has its bytes the other way round and doesn't say so: the right way round is the smoother one."""
    ch = struct.unpack('<H', data[22:24])[0]
    if data[:4] != b'RIFF' or ch not in (1, 2): return None
    a = array.array('h', data[512:len(data) - (len(data) - 512) % (2 * ch)])
    if sys.byteorder == 'big': a.byteswap()
    b = array.array('h', a); b.byteswap()
    rough = lambda x: sum(abs(x[i + ch] - x[i]) for i in range(len(x) - ch))
    if rough(b) < rough(a): a = b
    if sys.byteorder == 'big': a.byteswap()
    return ch, a.tobytes()

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    d, n = os.path.join(sys.argv[1], 'ROLAND', 'SP-404SX', 'SMPL'), 0
    for f in sorted(os.listdir(d)):
        if len(f) != 12 or not f.upper().endswith('.TMP') or f[0].upper() not in 'ABCDEFGHIJ' or not f[1:8].isdigit(): continue
        with open(os.path.join(d, f), 'rb') as x: r = audio(x.read())
        out = f'rescued_{f[0].upper()}{int(f[1:8])}.wav'
        if not r or not r[1]: print(f'{f}: not a whole pad file'); continue
        if os.path.exists(out): print(f'{out} is there already: not written'); continue
        with wave.open(out, 'wb') as w: w.setparams((r[0], 2, 44100, 0, 'NONE', '')); w.writeframes(r[1])
        print(f'{f} -> {out}, {len(r[1]) / 88200 / r[0]:.1f} s')
        n += 1
    if not n: print('no .TMP file rescued')

if __name__ == '__main__': main()
