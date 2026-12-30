"""SP-404SX/A EXTRAfirmware: what of the unit is ours, for add-ons (docs/ADDONS.md, "Compatibility").

build.py writes the map with every build (build/addon-map.json) and checks the registered add-ons against it;
sdk/addon_pack.py checks a new add-on against it. Addresses are run-time addresses, as text ("0x0C080400"); every
range is start (in it) .. end (not in it)."""
import glob, json, os, re

HERE = os.path.dirname(os.path.abspath(__file__))
REGISTRY = os.path.join(HERE, '..', '..', 'addons', 'registry')
ADDON_H = os.path.join(HERE, '..', '..', 'sdk', 'addon.h')
FORMAT = 1
BASE, IMAGE_END = 0x0C080000, 0x0C139000       # Roland's 1.07 image, rounded up to 4 KB

def hx(a): return f'0x{a:08X}'

def api():
    """The API's (major, minor), from sdk/addon.h."""
    s = open(ADDON_H).read()
    return [int(re.search(rf'#define {n} +(\d+)', s).group(1)) for n in ('XAD_MAJOR', 'XAD_MINOR')]

def make_map(host, has_host, areas, sites, ram):
    """host: the release (241); areas: (name, start, end); sites: (name, kind, start, bytes); ram: (start, end)."""
    return {'format': FORMAT, 'host': host, 'api': api() if has_host else None, 'image': [hx(BASE), hx(IMAGE_END)],
            'areas': [{'name': n, 'start': hx(a), 'end': hx(b)} for n, a, b in sorted(areas, key=lambda x: x[1])],
            'sites': [{'name': n, 'kind': k, 'start': hx(a), 'end': hx(a + z)} for n, k, a, z in sorted(sites, key=lambda x: x[2])],
            'ram': [{'name': 'heap RAM', 'start': hx(ram[0]), 'end': hx(ram[1])}]}

def load(path):
    m = json.load(open(path))
    if m.get('format') != FORMAT: raise ValueError(f'{path}: not an add-on map of format {FORMAT}')
    return m

def hit(m, addr):
    """What of ours `addr` is in: text, or None."""
    for key, what in (('areas', 'our area'), ('sites', 'our patch site'), ('ram', 'our RAM')):
        for r in m[key]:
            if int(r['start'], 16) <= addr < int(r['end'], 16): return f"{what} {r['name']} ({r['start']}..{r['end']})"
    return None

def covers(m, addrs):
    """The addresses no area and no site of the map covers."""
    r = [range(int(x['start'], 16), int(x['end'], 16)) for k in ('areas', 'sites') for x in m[k]]
    return [a for a in addrs if not any(a in x for x in r)]

def check_registry(m, folder=REGISTRY):
    """Every registered add-on (its NAME.json, from addon_pack.py) against the map: ['NORM 1: 0x... is ...']."""
    bad = []
    for p in sorted(glob.glob(os.path.join(folder, '*.json'))):
        e = json.load(open(p))
        for a in sorted({int(x, 16) for x in e['addresses'] + e['writes']}):
            h = hit(m, a)
            if h: bad.append(f"add-on {e['name']} {e['version']} uses {hx(a)}, now {h}")
    return bad
