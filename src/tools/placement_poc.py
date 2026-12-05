#!/usr/bin/env python3
"""Proof of concept: placement out of the C source, into a table.

Today every function carries its place in a section attribute (CHR(page), MUTE(tick), PAN(fill), ...) and link.ld
maps ~135 section names onto the reclaimed areas by hand. This script shows the same image can be built with
  * no section attribute on any function (they are stripped from the preprocessed source here),
  * -ffunction-sections (the compiler names each function's section .text.<function>),
  * a linker script generated from a table "area -> functions in order" (taken here from the baseline build's map).
It then compares every loaded section of the result with the baseline, byte for byte.

usage: python3 placement_poc.py <a repo tree that has just been built with build.py> <empty work dir>
Research tool; it changes nothing in the tree. Needs the same cross toolchain as build.py. (Done since: build.py's
AREAS / PLACEMENT tables generate build/link.ld; on today's tree there are no attributes left to strip.)
"""
import fnmatch, os, re, shutil, subprocess, sys

if len(sys.argv) != 3:
    sys.exit(__doc__)
ROOT, WORK = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
FW, BUILD = os.path.join(ROOT, 'src', 'firmware'), os.path.join(ROOT, 'build')   # source, build products
os.makedirs(WORK, exist_ok=True)
# build.py's CF + SIZE_FLAGS and its define
CF = ('-m4-nofpu -mb -Os -ffreestanding -fno-pic -fno-builtin -nostdlib -fno-asynchronous-unwind-tables '
      '-fno-jump-tables -fno-optimize-sibling-calls -fno-move-loop-invariants -fno-tree-ch -fno-code-hoisting '
      '-fno-if-conversion -DPOL_ASM').split()
GCC, LD, NM, OBJDUMP, OBJCOPY = ('sh4-linux-gnu-' + t for t in ('gcc', 'ld', 'nm', 'objdump', 'objcopy'))


def run(cmd, cwd=WORK):
    return subprocess.run(cmd, cwd=cwd, check=True, capture_output=True, text=True).stdout


for f in ('extra.elf', 'extra.map', 'ratio.o', 'stubs.o'):
    if not os.path.exists(os.path.join(BUILD, f)):
        sys.exit(f'{f} missing in {BUILD}: run build.py first')
# 1. the source without placement: preprocess, drop every section(".text...") attribute (noinline etc. stay)
run([GCC, *CF, '-E', os.path.join(FW, 'extra.c'), '-o', os.path.join(WORK, 'vari.i')])
src = open(os.path.join(WORK, 'vari.i')).read()
stripped = 0


def strip(m):
    global stripped
    if (m.group(1) + (m.group(2) or '')).startswith('.text'):
        stripped += 1
        return ''
    return m.group(0)


src = re.sub(r'section\s*\(\s*"([^"]*)"\s*(?:"([^"]*)")?\s*\)', strip, src)
open(os.path.join(WORK, 'vari_f.i'), 'w').write(src)
run([GCC, *CF, '-ffunction-sections', '-fpreprocessed', '-x', 'c', '-c', 'vari_f.i', '-o', 'vari_f.o'])
for f in ('ratio.o', 'stubs.o'):
    shutil.copy(os.path.join(BUILD, f), WORK)
# 2. the table: per output section of the baseline map, its input sections in order; C functions by address
have = {l.split()[1] for l in run([OBJDUMP, '-h', 'vari_f.o']).splitlines()
        if len(l.split()) > 2 and l.split()[1].startswith('.text.')}
funcs = [(int(f[0], 16), f[2]) for f in (l.split() for l in run([NM, '-n', os.path.join(BUILD, 'extra.elf')]).splitlines())
         if len(f) == 3 and f[1] in 'tT']
mp = open(os.path.join(BUILD, 'extra.map')).read().splitlines()
ent, osec, i = {}, None, 0
while i < len(mp):
    l = mp[i]
    m = re.match(r'^(\.[\w.]+)\s+0x[0-9a-f]+\s+0x[0-9a-f]+\s*$', l)
    if m:
        osec = m.group(1); ent[osec] = []; i += 1; continue
    m = re.match(r'^ (\.[\w.*]+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S+)$', l)
    if m and osec:
        ent[osec].append((m.group(1), int(m.group(2), 16), int(m.group(3), 16), m.group(4)))
    elif osec and re.match(r'^ (\.[\w.*]+)$', l) and i + 1 < len(mp):
        m2 = re.match(r'^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S+)$', mp[i + 1])
        if m2:
            ent[osec].append((l.strip(), int(m2.group(1), 16), int(m2.group(2), 16), m2.group(3))); i += 1
    i += 1
# 3. the linker script: each `*(.text.x)` pattern of today's script becomes the functions that landed there
ld = re.sub(r'\n\s+(\*\(\.text[^\n]*\} > )', r' \1', open(os.path.join(BUILD, 'link.ld')).read())
out, placed = [], 0
for line in ld.splitlines():
    m = re.match(r'^(\s*)(\.\w+) : \{ (.*)\} > (\w+)(.*)$', line)
    if not m or m.group(2) not in ent:
        out.append(line); continue
    ind, o, body, region, tail = m.groups()
    used, new = set(), []
    for tok in re.findall(r'\*\([^)]*\)|[^*\s][^;]*;', body):
        pm = re.match(r'\*\(([^)]*)\)', tok)
        if not pm:
            new.append(tok.strip()); continue
        pat = pm.group(1)
        for k, (name, addr, size, obj) in enumerate(ent[o]):
            if k in used or not fnmatch.fnmatchcase(name, pat) or size == 0: continue
            used.add(k)
            if obj == 'extra.o' and name.startswith('.text'):
                for a, fn in funcs:
                    if addr <= a < addr + size and '.text.' + fn in have:
                        new.append(f'*(.text.{fn})'); placed += 1
            else:
                new.append(f'*({name})')
        if not pat.startswith('.text') and f'*({pat})' not in new:
            new.append(f'*({pat})')
    out.append(f'{ind}{o} : {{ {" ".join(new)} }} > {region}{tail}')
open(os.path.join(WORK, 'link_f.ld'), 'w').write('\n'.join(out) + '\n')
subprocess.run([LD, '-EB', '--no-warn-rwx-segments', '-z', 'noexecstack', '-T', 'link_f.ld', '-Map', 'vari_f.map',
                '-o', 'vari_f.elf', 'stubs.o', 'vari_f.o', 'ratio.o'], cwd=WORK, check=True, capture_output=True)
# 4. compare every loaded section with the baseline


def sections(elf):
    d = {}
    for l in run([OBJDUMP, '-h', elf]).splitlines():
        f = l.split()
        if len(f) >= 7 and f[0].isdigit() and 'LOAD' in run([OBJDUMP, '-h', '-j', f[1], elf]):
            d[f[1]] = int(f[2], 16)
    return d


base = os.path.join(BUILD, 'extra.elf')
n = bad = 0
for s, size in sections(base).items():
    if not size: continue
    n += 1
    run([OBJCOPY, '-O', 'binary', '-j', s, base, 'a.bin']); run([OBJCOPY, '-O', 'binary', '-j', s, 'vari_f.elf', 'b.bin'])
    x, y = open(os.path.join(WORK, 'a.bin'), 'rb').read(), open(os.path.join(WORK, 'b.bin'), 'rb').read()
    if x != y:
        bad += 1; print(f'DIFFERENT {s}: {len(x)} B vs {len(y)} B')
print(f'{stripped} section attributes stripped, {placed} functions placed from the table, '
      f'{n} loaded sections compared, {bad} different')
sys.exit(1 if bad else 0)
