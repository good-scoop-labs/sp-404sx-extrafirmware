#!/usr/bin/env python3
"""Builds an add-on file for the SP-404SX/A EXTRAfirmware from C (docs/ADDONS.md).

Compiles with the firmware's own flags, links at 0, turns the linker's relocations into the file's list, checks the
result, and writes NAME.BIN for the card's /EXTRA folder and NAME.json (what it is and which addresses it uses: the
registry's format). It stops at: an undefined symbol, a relocation that isn't a whole aligned word, an instruction the
unit's SH-2A doesn't have, an address of ours (the firmware's areas, patch sites and memory: addon-map.json).

usage: python3 sdk/addon_pack.py mine.c [more.c ...] -o NAME.BIN [--map addon-map.json] [--writes 0x0C012345 ...]
Needs gcc and binutils for sh4-linux-gnu on PATH (docs/DEVELOPMENT.md).
"""
import argparse, json, os, re, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, '..', 'src', 'tools')
sys.path.insert(0, TOOLS)
import addonmap, build                               # (the firmware's compiler flags and instruction list)

T = 'sh4-linux-gnu-'
HDR = struct.Struct('>IIIBBHIIII8sHBB')              # struct xad_hdr
INFO = struct.Struct('>8sHBBI')                      # struct xad_info
MAGIC, MEM_MAX = 0x58414401, 0x10000
BUTTONS = {0: 'SUB PAD', 32: 'REC', 33: 'RESAMPLE', 255: 'none'}
FOCUS, HOOKS = 0b10111100, 0xFF                      # XAD_FOCUS; every hook of the API
assert HDR.size == 44 and INFO.size == 16

class Refused(Exception): pass

def refuse(cond, msg):
    if cond: raise Refused(msg)

def run(*cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode: raise Refused(f'{os.path.basename(cmd[0])}: {r.stderr.strip()}')
    if r.stderr: sys.stderr.write(r.stderr)
    return r.stdout

def compile_link(srcs, defs, d, base=0):
    """The linked add-on (ELF) with its relocations kept."""
    objs = []
    for i, s in enumerate(srcs):
        objs.append(os.path.join(d, f'{i}.o'))
        run(T + 'gcc', *build.CF, '-Wall', '-Wextra', '-I', HERE, *(f'-D{x}' for x in defs), '-c', s, '-o', objs[-1])
    elf = os.path.join(d, f'm{base:x}.elf')
    script = os.path.join(d, f'm{base:x}.ld')
    text = open(os.path.join(HERE, 'addon.ld')).read()
    open(script, 'w').write(text.replace('  . = 0;', f'  . = {base:#x};', 1))
    und = {n for o in objs for n in run(T + 'nm', '-u', o).replace(' U ', ' ').split()}
    have = {l.split()[2] for o in objs for l in run(T + 'nm', '--defined-only', '-g', o).splitlines() if len(l.split()) == 3}
    refuse(und - have, f'undefined symbols: {" ".join(sorted(und - have))} (a division or a long long needs a routine that '
           'isn\'t there: use R_DIV)' if any(x.startswith('__') for x in und - have) else f'undefined symbols: {" ".join(sorted(und - have))}')
    refuse('addon_main' not in have, 'no addon_main (the entry function)')
    refuse('xad_info' not in have, 'no XAD_ADDON(name, version, button, hooks) line')
    run(T + 'ld', '-EB', '--no-warn-rwx-segments', '-z', 'noexecstack', '-q', '-T', script, '-o', elf, *objs)
    return elf

def section(elf, name):
    out = elf + name
    run(T + 'objcopy', '-O', 'binary', '-j', name, '--set-section-flags', f'{name}=alloc,load,contents', elf, out)
    return open(out, 'rb').read()

def symbols(elf):
    return {f[2]: int(f[0], 16) for f in (l.split() for l in run(T + 'nm', elf).splitlines()) if len(f) == 3}

def relocations(listing, image):
    """readelf -r's text -> the sorted byte offsets in .mod whose word takes the load address."""
    offs, sec = [], None
    for line in listing.splitlines():
        m = re.match(r"Relocation section '\.rela?(\.\S+)'", line)
        if m: sec = m.group(1); continue
        f = line.split()
        if len(f) < 3 or not f[2].startswith('R_SH_'): continue
        o = int(f[0], 16)
        refuse(sec != '.mod', f'a relocation in {sec}')
        refuse(f[2] != 'R_SH_DIR32', f'relocation {f[2]} at {o:#x}: only whole words (R_SH_DIR32) can be moved')
        refuse(o % 4, f'the relocated word at {o:#x} isn\'t aligned')
        refuse(o + 4 > image, f'a relocation at {o:#x}, outside the image')
        offs.append(o)
    refuse(len(set(offs)) != len(offs), 'a word is relocated twice')
    return sorted(offs)

def bad_instructions(dis):
    """objdump -d's text of the code: what isn't on the firmware's SH-2A list (literal pools aside)."""
    pool, seen = set(), []
    for line in dis.splitlines():
        p = line.split('\t')
        if len(p) < 3 or not p[0].strip().endswith(':') or not p[2].strip(): continue
        a, op = int(p[0].strip()[:-1], 16), p[2].split()[0]
        seen.append((a, op))
        if op in ('mov.l', 'mov.w') and len(p) > 3 and a not in pool:
            m = re.match(r'([0-9a-f]+) <', p[3])
            if m: pool.update(range(int(m.group(1), 16), int(m.group(1), 16) + (4 if op == 'mov.l' else 2), 2))
    return [(a, op) for a, op in seen if a not in pool and (op in build.DENY or op not in build.ALLOW)]

def constants(image, relocs):
    """The words of the image that are run-time addresses in Roland's image or in the unit's RAM."""
    words = {struct.unpack_from('>I', image, o)[0] for o in range(0, len(image), 4) if o not in relocs}
    return sorted(w for w in words if 0x0C000000 <= w < 0x0D000000)

def make_file(image, relocs, mem, entry, info, api):
    """Header, image, relocation list, sum."""
    name, version, button, _, hooks = info
    lst = b''.join(struct.pack('>H', o // 4) for o in relocs)
    lst += bytes(-len(lst) % 4)
    size = HDR.size + len(image) + len(lst)
    mem = max(mem, len(image) + len(lst))
    refuse(mem > MEM_MAX, f'it needs {mem} bytes of memory, the host gives {MEM_MAX} (ask R_MALLOC for more, and give it back)')
    refuse(entry % 2 or entry >= len(image), 'the entry is outside the code')
    h = lambda s: HDR.pack(MAGIC, size, s, *api, len(relocs), len(image), mem, entry, hooks, name, version, button, 0)
    total = sum(struct.unpack(f'>{size // 4}I', h(0) + image + lst)) & 0xFFFFFFFF
    return h(-total & 0xFFFFFFFF) + image + lst

def check_info(raw):
    refuse(len(raw) != INFO.size, 'one XAD_ADDON line, not more')
    info = INFO.unpack(raw)
    name, _, button, _, hooks = info
    refuse(not re.fullmatch(rb'[A-Z0-9_-]{1,8}\0*', name), f'the name {name!r}: 1 to 8 of A-Z 0-9 _ -')
    refuse(button not in BUTTONS, f'button {button}: {", ".join(f"{k} {v}" for k, v in BUTTONS.items())}')
    refuse(hooks & ~HOOKS, f'hooks {hooks:#x}: this API has no hook above {HOOKS.bit_length() - 1}')
    refuse(button != 255 and hooks & FOCUS != FOCUS, 'it has a launch button: it needs all of XAD_FOCUS')
    refuse(button == 255 and hooks & FOCUS, 'it has no launch button, so nothing of XAD_FOCUS is ever called')
    return info

def pack(srcs, amap, defs=(), writes=()):
    """(the file, the manifest)"""
    with tempfile.TemporaryDirectory() as d:
        elf = compile_link(srcs, defs, d)
        info = check_info(section(elf, '.xadinfo'))
        sym = symbols(elf)
        image = section(elf, '.mod')[:sym['xad_image_end']]
        relocs = relocations(run(T + 'readelf', '-r', '-W', elf), len(image))
        bad = bad_instructions(run(T + 'objdump', '-d', '-j', '.mod', f'--stop-address={sym["xad_text_end"]:#x}', elf))
        refuse(bad, 'instructions the unit\'s CPU may not have: ' + ', '.join(f'{op} at {a:#x}' for a, op in bad[:8]))
        api = addonmap.api()
        addrs = constants(image, set(relocs))
        clash = [f'{addonmap.hx(a)} is in {h}' for a in sorted({*addrs, *writes}) if (h := addonmap.hit(amap, a))]
        refuse(clash, 'it uses what belongs to the firmware: ' + '; '.join(clash))
        out = make_file(image, relocs, sym['xad_mem_end'], sym['addon_main'], info, api)
    name = info[0].rstrip(b'\0').decode()
    return out, {'name': name, 'version': info[1], 'api': api, 'button': BUTTONS[info[2]], 'checked_with': amap['host'],
                 'addresses': [addonmap.hx(a) for a in addrs], 'writes': [addonmap.hx(a) for a in sorted(writes)]}

def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('src', nargs='+'); ap.add_argument('-o', required=True, metavar='NAME.BIN')
    ap.add_argument('-D', action='append', default=[], metavar='NAME=VALUE')
    ap.add_argument('--map', default=os.path.join(build.BUILD, 'addon-map.json'),
                    help='the firmware release\'s addon-map.json (default: the last build\'s)')
    ap.add_argument('--writes', nargs='*', default=[], type=lambda x: int(x, 16), help='words of Roland\'s it changes while it is open')
    a = ap.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,8}(\.[A-Za-z0-9_-]{1,3})?', os.path.basename(a.o)):
        ap.error('-o: an 8.3 file name (the host passes over longer ones)')
    if not os.path.exists(a.map): ap.error(f'no {a.map}: build the firmware once, or give the release\'s with --map')
    try: out, manifest = pack(a.src, addonmap.load(a.map), a.D, a.writes)
    except (Refused, ValueError) as e: sys.exit(f'refused: {e}')
    js = os.path.splitext(a.o)[0] + '.json'
    open(a.o, 'wb').write(out)
    with open(js, 'w') as f: json.dump(manifest, f, indent=1); f.write('\n')
    h = HDR.unpack(out[:HDR.size])
    print(f'wrote {a.o}: {len(out)} bytes, image {h[6]}, memory {h[7]}, {h[5]} relocations, button {manifest["button"]}; '
          f'{js}: {len(manifest["addresses"])} addresses')

if __name__ == '__main__': main()
