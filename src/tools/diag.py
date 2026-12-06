#!/usr/bin/env python3
"""Decode DIAG.BIN, the diagnostics build's recorder file (/ROLAND/SP-404SX/DIAG.BIN; docs/DEV_NOTES.md "Diagnostics").

usage: python3 src/tools/diag.py DIAG.BIN          plain-text report (paste it into a hardware report)
       python3 src/tools/diag.py DIAG.BIN --csv    the intervals as CSV

The layout is src/firmware/feat/diag.h's struct diag_file (format 1). The writer's byte order is told by the mark at
offset 4 (0x0102): the unit writes big-endian, the host tests little-endian. A file of another format is refused.
"""
import struct, sys

FORMAT = 1
RING = 16
# struct diag_iv: ticks, blocks, passes, passes with more than 1 / 4 / 16 waiting, speed x channels max (16.16),
# queue max, voices max, spare
IV = 'IIIIIIIHBB'
IV_FIELDS = ('ticks', 'blocks', 'passes', 'p1', 'p4', 'p16', 'smax', 'qmax', 'vmax', 'spare')
# the counters, in feat/diag.h's order (DC_...)
COUNTERS = (('brk', 'a note gave up its turn (drain break)'),
            ('pol_restart', 'POL note restarted at its own pitch'),
            ('rd_short', 'forward card read short or failed (rd hook)'),
            ('rv_short', 'reverse card read short or failed (rvio hook)'),
            ('cache_short', 'POL cache piece read short'),
            ('save_ok', 'settings saves done'),
            ('save_fail', 'settings saves failed'),
            ('load', 'settings loads (after PAD_INFO)'),
            ('bad_vari', 'VARISPD.BIN missing or invalid at a load'),
            ('bad_chroma', 'CHROMA.BIN missing or invalid at a load'),
            ('bad_mute', 'MUTEGRP.BIN missing or invalid at a load'),
            ('bad_pan', 'PAN.BIN missing or invalid at a load'),
            ('bad_chop', 'CHOP.BIN missing or invalid at a load'),
            ('chop_load_fail', 'chop slice load failed'),
            ('chop_repost', 'chop command lost, posted again'),
            ('diag_fail', 'DIAG.BIN writes failed'))


def decode(data):
    if len(data) < 40 or data[:4] != b'DIAG':
        raise ValueError('not a DIAG.BIN file')
    e = '>' if struct.unpack_from('>H', data, 4)[0] == 0x0102 else '<'
    if struct.unpack_from(e + 'H', data, 4)[0] != 0x0102:
        raise ValueError('byte order mark not found')
    version, size, ncnt = struct.unpack_from(e + 'HHH', data, 6)
    if version != FORMAT:
        raise ValueError(f'format {version}: this reader knows format {FORMAT} only')
    ivs = struct.calcsize(e + IV)
    want = 40 + ivs + 4 * ncnt + RING * ivs
    if size != want or len(data) < size:
        raise ValueError(f'size {size} (file {len(data)} B), format {FORMAT} with {ncnt} counters is {want} B')
    d = dict(order='big-endian' if e == '>' else 'little-endian', size=size,
             id=data[12:28].split(b'\0')[0].decode('ascii', 'replace'))
    d['ticks'], d['writes'], d['closed'] = struct.unpack_from(e + 'III', data, 28)
    iv = lambda o: dict(zip(IV_FIELDS, struct.unpack_from(e + IV, data, o)))
    d['total'] = iv(40)
    o = 40 + ivs
    d['counters'] = list(struct.unpack_from(e + f'{ncnt}I', data, o))
    o += 4 * ncnt
    n = min(d['closed'], RING)
    d['intervals'] = [(k, iv(o + ((k - 1) % RING) * ivs)) for k in range(d['closed'] - n + 1, d['closed'] + 1)]
    return d


def sx(v):                                      # speed x channels, 16.16 -> 2 decimals
    return f'{v / 65536:.2f}'


def report(d):
    t = d['total']
    out = [f"DIAG.BIN format {FORMAT}, build {d['id']}, {d['size']} B ({d['order']})",
           f"since power-on: {d['ticks']} ticks ({d['ticks'] / 10:.1f} s), written {d['writes']} times, "
           f"{d['closed']} intervals (last {len(d['intervals'])} kept)",
           f"totals: blocks {t['blocks']}, drain passes {t['passes']}, passes with >1 waiting {t['p1']}, >4 {t['p4']}, "
           f">16 {t['p16']}; queue max {t['qmax']}; voices max {t['vmax']}; speed x channels max {sx(t['smax'])}; "
           f"sounding {t['ticks'] / 10:.1f} s",
           'intervals (oldest first):']
    for k, v in d['intervals']:
        out.append(f"  #{k:<4} {v['ticks'] / 10:6.1f} s  blocks {v['blocks']:6}  passes {v['passes']:5}  "
                   f">1 {v['p1']:5}  >4 {v['p4']:5}  >16 {v['p16']:5}  queue max {v['qmax']:3}  voices {v['vmax']:2}  "
                   f"speed x ch {sx(v['smax']):>6}")
    out.append('counters:')
    for i, v in enumerate(d['counters']):
        name, text = COUNTERS[i] if i < len(COUNTERS) else (f'counter{i}', '(not known to this reader)')
        out.append(f'  {text:<46} {v}')
    return '\n'.join(out) + '\n'


def csv(d):
    rows = ['interval,seconds,blocks,passes,over1,over4,over16,queue_max,voices_max,speed_x_channels_max']
    for k, v in d['intervals']:
        rows.append(f"{k},{v['ticks'] / 10:.1f},{v['blocks']},{v['passes']},{v['p1']},{v['p4']},{v['p16']},"
                    f"{v['qmax']},{v['vmax']},{sx(v['smax'])}")
    return '\n'.join(rows) + '\n'


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    if len(args) != 1:
        sys.exit(__doc__)
    try:
        d = decode(open(args[0], 'rb').read())
    except ValueError as err:
        sys.exit(f'{args[0]}: {err}')
    sys.stdout.write(csv(d) if '--csv' in sys.argv else report(d))
