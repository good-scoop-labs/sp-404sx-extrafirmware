"""Add-on tooling: sdk/roland107.h is what roland.h gives and names nothing of ours; the map and the registry check; the
pack tool's refusals; and, with the SH toolchain (on PATH, or SH_PREFIX=<its bin directory>), the example add-on packed,
relocated as the linker would do it, and taken by the host (test_addon).
usage: python3 src/tests/test_addon_py.py [the built test_addon]"""
import json, os, re, shutil, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
if os.environ.get('SH_PREFIX'): os.environ['PATH'] = os.environ['SH_PREFIX'] + os.pathsep + os.environ['PATH']
sys.path[:0] = [os.path.join(ROOT, 'sdk'), os.path.join(ROOT, 'src', 'tools')]
import addon_pack as ap, addonmap as am, build, gen_roland107

n = 0


def ok(cond, what):
    global n
    n += 1
    assert cond, what


def refused(fn, *a, why):
    try: fn(*a)
    except ap.Refused as e: ok(why in str(e), f'refused, but not for {why!r}: {e}')
    else: raise AssertionError(f'not refused: {why}')


def tools(m):
    text = gen_roland107.generate()
    ok(open(gen_roland107.OUT).read() == text, 'sdk/roland107.h: run python3 sdk/gen_roland107.py')
    code = [line.split('/*')[0] for line in text.splitlines() if line.startswith('#define')]
    addrs = [int(x, 16) for line in code for x in re.findall(r'0x0C[0-9A-F]{6}', line)]
    ok(len(addrs) > 30 and not [am.hx(a) for a in addrs if am.hit(m, a)], 'roland107.h names something of ours')
    # the map
    ok(am.hit(m, 0x0C08948C) and am.hit(m, 0x0C08948F) and not am.hit(m, 0x0C089490), 'a patch site, to its last byte')
    ok(am.hit(m, 0x0C080400) and not am.hit(m, 0x0C080800) and am.hit(m, 0x0CE34C53) and not am.hit(m, 0x0CE34C54), 'areas, RAM')
    ok(am.covers(m, [0x0C080400, 0x0C0C5000, 0x0C08948C]) == [0x0C0C5000], 'covers')
    # the registry
    ok(am.check_registry(m) == [], 'a registered add-on clashes')
    for key in ('addresses', 'writes'):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, 'CLASH.json')
            e = {'name': 'CLASH', 'version': 3, 'addresses': ['0x0C0D2940'], 'writes': []}
            with open(p, 'w') as f: json.dump(e, f)
            ok(am.check_registry(m, d) == [], 'no clash')
            e[key] = ['0x0C0D2940', '0x0C08948C']
            with open(p, 'w') as f: json.dump(e, f)
            bad = am.check_registry(m, d)
            ok(len(bad) == 1 and 'CLASH 3' in bad[0] and '0x0C08948C' in bad[0], f'a clash in {key}: {bad}')
    # the C side's constants and the tool's
    h = open(am.ADDON_H).read()
    ok(all(f'{v:#x}' in h.lower() for v in (ap.MAGIC, ap.MEM_MAX)), 'magic, memory limit')


def lists():
    """What the pack tool reads out of readelf, objdump and the info block."""
    head = "Relocation section '.rela.mod' at offset 0x100 contains 1 entry:\n"
    row = lambda o, t='R_SH_DIR32': f'{o:08x}  00000101 {t}             00000000   .mod + 10\n'
    ok(ap.relocations(head + row(8) + row(4), 64) == [4, 8], 'relocations, sorted')
    refused(ap.relocations, head + row(4, 'R_SH_REL32'), 64, why='only whole words')
    refused(ap.relocations, head + row(6), 64, why='aligned')
    refused(ap.relocations, head + row(64), 64, why='outside the image')
    refused(ap.relocations, head + row(4) + row(4), 64, why='twice')
    refused(ap.relocations, head.replace('.mod', '.xadinfo') + row(4), 64, why='a relocation in .xadinfo')
    dis = '   0:\td0 01       \tmov.l\t8 <x+0x8>,r0\t! 1\n   2:\t00 0b       \trts\t\n   4:\t00 09       \tnop\t\n   8:\t04 83       \tpref\t@r4\n'
    ok(ap.bad_instructions(dis) == [], 'a literal that looks like an instruction')
    ok(ap.bad_instructions(dis.replace('8 <', 'c <')) == [(8, 'pref')], 'a forbidden instruction')
    ok(ap.bad_instructions('   0:\tff ff       \t.word 0xffff\n') == [(0, '.word')], 'not an instruction at all')
    info = lambda name=b'A', button=33, hooks=0xBE: ap.INFO.pack(name, 1, button, 0, hooks)
    ok(ap.check_info(info())[2] == 33 and ap.check_info(info(button=255, hooks=2)), 'info')
    refused(ap.check_info, info(name=b''), why='name')
    refused(ap.check_info, info(name=b'a b'), why='name')
    refused(ap.check_info, info(button=34), why='button 34')
    refused(ap.check_info, info(hooks=0x1BE), why='no hook')
    refused(ap.check_info, info(hooks=0x3E), why='XAD_FOCUS')
    refused(ap.check_info, info(button=255), why='XAD_FOCUS')
    refused(ap.check_info, info() * 2, why='one XAD_ADDON')
    inf = ap.INFO.unpack(info())
    f = ap.make_file(bytes(range(16)), [4, 8, 12], 16, 2, inf, [0, 1])
    ok(len(f) == 44 + 16 + 8 and sum(struct.unpack(f'>{len(f) // 4}I', f)) & 0xFFFFFFFF == 0, 'size and sum')
    h = ap.HDR.unpack(f[:44])
    ok(h[5:9] == (3, 16, 24, 2) and f[60:] == bytes([0, 1, 0, 2, 0, 3, 0, 0]), 'memory holds the list; the list')
    refused(ap.make_file, bytes(16), [], 0x10004, 0, inf, [0, 1], why='memory')
    refused(ap.make_file, bytes(16), [], 16, 16, inf, [0, 1], why='entry')
    refused(ap.make_file, bytes(16), [], 16, 1, inf, [0, 1], why='entry')


HEAD = '#include "addon.h"\n#include "roland107.h"\n'
INFO = 'XAD_ADDON("T", 1, XAD_BTN_NONE, XAD_HOOK(H_TICK));\n'
MAIN = 'int addon_main(int hook, long a, long b) { (void)hook; (void)a; (void)b; %s return 0; }\n'


def real(m, host):
    """With the compiler."""
    ex = os.path.join(ROOT, 'sdk', 'example', 'example.c')
    with tempfile.TemporaryDirectory() as d:
        for defs in ((), ('EX_BUTTON=0',)):
            out, man = ap.pack([ex], m, defs)
            ok(man['name'] == 'EXAMPLE' and man['button'] == ('SUB PAD' if defs else 'RESAMPLE') and not man['writes'], 'the manifest')
            ok('0x0C0D2940' in man['addresses'], 'R_OPEN in the manifest')
        # the file, relocated by hand, is what the linker makes for that address
        h = ap.HDR.unpack(out[:44])
        nrel, size = h[5], h[6]
        rel = struct.unpack_from(f'>{nrel}H', out, 44 + size)
        ok(nrel > 5, 'the example has relocations')
        for base in (0x0CE40000, 0x0CF12348):
            img = bytearray(out[44:44 + size])
            for r in rel: struct.pack_into('>I', img, 4 * r, struct.unpack_from('>I', img, 4 * r)[0] + base)
            ok(ap.section(ap.compile_link([ex], defs, d, base), '.mod')[:size] == bytes(img), f'relocated to {base:#x}')
        if host:
            p = os.path.join(d, 'EX.BIN')
            with open(p, 'wb') as f: f.write(out)
            r = subprocess.run([host, p], capture_output=True, text=True)
            ok(r.returncode == 0 and 'loaded: EXAMPLE version 1, button 0' in r.stdout, f'the host: {r.stdout}{r.stderr[-500:]}')
        p = os.path.join(d, 't.c')

        def src(text, why, writes=()):
            with open(p, 'w') as f: f.write(text)
            if why: refused(ap.pack, [p], m, (), writes, why=why)
            else: ok(ap.pack([p], m)[0], text)
        src(HEAD + INFO + MAIN % '', None)
        src(HEAD + INFO + MAIN % '', 'our patch site', [0x0C08948C])                # --writes
        src(HEAD + INFO + MAIN % 'return (int)(a / b);', 'undefined symbols')
        src(HEAD + INFO + MAIN % 'extern int nowhere(void); return nowhere();', 'undefined symbols: ')
        src(HEAD + INFO, 'no addon_main')
        src(HEAD + MAIN % '', 'no XAD_ADDON')
        src(HEAD + INFO + MAIN % '__asm__("pref @r4");', 'instructions')
        src(HEAD + INFO + MAIN % '*(volatile int *)0x0C08948C = 1;', 'our patch site play request')
        src(HEAD + INFO + MAIN % '((void (*)(void))0x0C080500)();', 'our area')
        src(HEAD + INFO + MAIN % '*(volatile int *)0x0CE33C60 = 1;', 'our RAM')
        src(HEAD + INFO + 'static volatile char big[0x10000];\n' + MAIN % 'big[a] = 1;', 'memory')
        src(HEAD + INFO + 'struct __attribute__((packed)) { char c; const void *p; } u = { 1, "x" };\n' + MAIN % 'u.c = 2;', "isn't aligned")


def main():
    m = json.loads(json.dumps(build.addon_map()))
    ok(m['host'] >= 241, 'the release, from the version text')
    tools(m)
    lists()
    more = ''
    if shutil.which('sh4-linux-gnu-gcc'): real(m, sys.argv[1] if sys.argv[1:] else None)
    else: more = ' (no SH toolchain: the example not packed)'
    print(f'add-on tooling: {n} checks passed{more}')


main()
