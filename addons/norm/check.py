#!/usr/bin/env python3
"""What NORM should show for every pad of a card, worked out on a computer. Reads only.

usage: python3 addons/norm/check.py /Volumes/CARD        (the card, or a copy of its ROLAND folder's parent)"""
import array, os, struct, sys

def shows(entry, data):
    """entry: the pad's 32 bytes of PAD_INFO.BIN; data: its file. The three characters."""
    _, size, start, end = struct.unpack('>4I', entry[:16])
    wav, ch = entry[21], entry[22]
    frame = 2 * ch
    if ch not in (1, 2): return '---'
    end = min(end, size)
    if end <= max(start, 512): return '---'
    lo = 512 + (max(start, 512) - 512) // frame * frame
    hi = 512 + -(-(end - 512) // frame) * frame
    if hi > size: hi -= frame
    if hi <= lo: return '---'
    if len(data) < hi: return 'Err'
    a = array.array('h', data[lo:hi])
    if (sys.byteorder == 'little') != bool(wav): a.byteswap()
    peak = max(max(a), -min(a))
    if not peak: return '---'
    n = 0
    while n < 99 and 32767 ** 20 >= peak ** 20 * 10 ** (n + 1): n += 1        # 20 log10(32767 / peak) >= n + 1, exactly
    return f'G{n:2d}'

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    d = os.path.join(sys.argv[1], 'ROLAND', 'SP-404SX', 'SMPL')
    info = open(os.path.join(d, 'PAD_INFO.BIN'), 'rb').read()
    for i in range(120):
        e = info[32 * i:32 * i + 32]
        f = os.path.join(d, f'{"ABCDEFGHIJ"[i // 12]}00000{i % 12 + 1:02d}.{"WAV" if e[21] else "AIF"}')
        if os.path.exists(f): print(f'{"ABCDEFGHIJ"[i // 12]}{i % 12 + 1:<2d}  {shows(e, open(f, "rb").read())}')

if __name__ == '__main__': main()
