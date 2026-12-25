#!/usr/bin/env python3
"""Build a machine-readable NOVA Recipe v1 catalog for the Android exporter (MINH-99).

Usage:
  python3 gen/mkrecipe_catalog.py [out/NOVALUTS.BIN] [docs/recipe-catalog.json]

The film keys and variant pack indices are extracted from the committed generated src/looks.c.
Variant names and built-in LUT names come from the release NOVALUTS.BIN (326 records): if that pack is
not present the script still emits the film/LUT index skeleton and marks pack_resolved=false; run
`python3 gen/mkluts.py` first (needs the Film-Luts checkout and t3mujinpack data described there) to
resolve every name reproducibly. V-Log companion rules and the strict acceptance rules live in src/feat.c.
"""
import hashlib, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEV = os.path.join(HERE, '..')
ROOT = os.path.abspath(os.path.join(DEV, '..'))
PACK = sys.argv[1] if len(sys.argv) > 1 else os.path.join(DEV, 'out', 'NOVALUTS.BIN')
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(DEV, 'docs', 'recipe-catalog.json')

def read_bytes(p):
    with open(p, 'rb') as f: return f.read()

def sha(p):
    return hashlib.sha256(read_bytes(p)).hexdigest()

looks_src = read_bytes(os.path.join(DEV, 'src', 'looks.c')).decode('utf-8')
looks_h = read_bytes(os.path.join(DEV, 'src', 'looks.h')).decode('utf-8')
feat_src = read_bytes(os.path.join(DEV, 'src', 'feat.c'))

# group names as generated in looks.c
gm = re.search(r'const char \*const look_groups\[\]=\{([^}]*)\};', looks_src)
groups = re.findall(r'"((?:[^"\\]|\\.)*)"', gm.group(1)) if gm else []
entry_re = re.compile(
    r'^\s*\{(?P<name>"(?:[^"\\]|\\.)*"),(?P<desc>"(?:[^"\\]|\\.)*"),\{(?P<rec>[^}]*)\},'
    r'(?P<fam>[A-Za-z_][A-Za-z0-9_]*|0),(?P<has_fam>\d+),(?P<family_src>-?\d+),(?P<group>\d+),'
    r'(?P<mono>\d+),(?P<lut>-?\d+),(?P<grain>\d+),(?P<nvar>\d+),\{(?P<vars>[^}]*)\},'
    r'(?P<lutname>"(?:[^"\\]|\\.)*")\},?\s*$', re.M)
body = looks_src.split('const look looks[]={', 1)[1].split('};', 1)[0]
raw_films = []
for line in body.splitlines():
    m = entry_re.match(line)
    if not m: continue
    d = m.groupdict()
    raw_films.append({
        'name': json.loads(d['name']),
        'desc': json.loads(d['desc']),
        'group': groups[int(d['group'])] if int(d['group']) < len(groups) else int(d['group']),
        'mono': bool(int(d['mono'])),
        'lut_pack_index': int(d['lut']),
        'lut_pack_name': json.loads(d['lutname']),
        'grain_default': int(d['grain']),
        'nvar': int(d['nvar']),
        'var_pack_indices': [int(x) for x in d['vars'].split(',') if x.strip() not in ('', '-1')],
    })
if not raw_films:
    raise SystemExit('could not parse src/looks.c entries')

# optional NOVALUTS.BIN names
pack_names = None
if os.path.exists(PACK):
    b = read_bytes(PACK)
    if len(b) >= 8 and b[:4] == b'NLUT':
        cnt = int.from_bytes(b[4:6], 'little'); recsz = int.from_bytes(b[6:8], 'little')
        pack_names = []
        for i in range(cnt):
            off = 8 + i * recsz
            if off + 20 > len(b): break
            pack_names.append(b[off:off + 20].split(b'\0', 1)[0].decode('ascii', 'strict'))
        if len(pack_names) != cnt: pack_names = pack_names[:len(pack_names)]

def pname(idx, fallback=None):
    if pack_names is not None and 0 <= idx < len(pack_names):
        return pack_names[idx]
    return fallback

films = []
seen_film = {}
for f in raw_films:
    variants = []
    for k, pi in enumerate(f['var_pack_indices'], 1):
        variants.append({'index': k, 'pack_index': pi, 'name': pname(pi, '') or None})
    if not variants and f['nvar']:
        variants = [{'index': k, 'pack_index': None, 'name': None} for k in range(1, f['nvar'] + 1)]
    entry = {
        'key': f['name'],
        'group': f['group'],
        'mono': f['mono'],
        'grain_default': f['grain_default'],
        'lut_pack_index': f['lut_pack_index'] if f['lut_pack_index'] >= 0 else None,
        'lut_pack_name': f['lut_pack_name'] or None,
        'variants': variants,
    }
    if f['lut_pack_index'] >= 0 and pack_names is None:
        entry['film_lut_name_unresolved'] = True
    films.append(entry)
    seen_film.setdefault(f['name'], []).append(len(films) - 1)

builtin_luts = []
if pack_names is not None:
    builtin_luts.extend(pack_names)
builtin_luts.extend(['V-Log L V-Gamut', 'V-Log L lift'])       # src/vlogluts.h, always present

variant_names = {}
for f in films:
    for v in f['variants']:
        if v['name']: variant_names.setdefault(v['name'], []).append(f['key'] + ':' + str(v['index']))
dup_films = {k: v for k, v in seen_film.items() if len(v) > 1}
dup_variants = {k: v for k, v in variant_names.items() if len(v) > 1}
dup_luts = {}
for i, n in enumerate(builtin_luts):
    dup_luts.setdefault(n, []).append(i)
dup_luts = {k: v for k, v in dup_luts.items() if len(v) > 1}

companions = [
    {'film': 'V-Log L', 'lut': 'V-Log L V-Gamut', 'base': 'camera',
     'rule': 'builtin companion must be explicit; missing, card or different LUT is rejected'},
    {'film': 'V-Log L (709 colour)', 'lut': 'V-Log L lift', 'base': 'camera',
     'rule': 'builtin companion must be explicit; missing, card or different LUT is rejected'},
]

core = {
    'schema': 1,
    'format': 'NOVA-RECIPE/1',
    'pack_resolved': pack_names is not None,
    'pack_records': len(pack_names) if pack_names is not None else None,
    'notes': [
        'Use film.key exactly (looks[].name), not the marketing stock name.',
        'Use variant.name exactly as emitted from feat_film_var_name; - is the canonical scan.',
        'Use lut builtin:<builtin_luts entry> or card:<STEM>.CUB; STEM is 1..8 uppercase A-Z, 0-9, _.',
        'Only card LUTs may use base=vlog, and then film and variant must be -.',
        'Recipe files live in NOVAREC/R1.NVR .. R8.NVR, at most 512 bytes, LF only, CRC-32/ISO-HDLC last.',
        'Never choose the first duplicate: names listed under conflicts are ambiguous and must be rejected.',
    ],
    'films': films,
    'builtin_luts': builtin_luts,
    'companions': companions,
    'conflicts': {
        'duplicate_film_keys': dup_films,
        'duplicate_variant_names_global': dup_variants,
        'duplicate_builtin_lut_names': dup_luts,
    },
    'field_rules': {
        'name': '1..24 ASCII letters/digits/space/-/_ no surrounding whitespace',
        'film': '- or films[].key', 'variant': '- or variants[].name', 'strength': '0..100',
        'lut': '- or builtin:<name> or card:<STEM>.CUB', 'base': 'camera|vlog',
        'lut_opacity': '0..100 (no LUT requires 100)', 'film_wb': '0|1',
        'wb': 'ab,gm each -12..12 (+ amber/green)', 'grain': 'level 0..4,type 0|1',
        'tone': 'contrast,shadows,highlights,midtones -50..50; black,white 0..30',
        'sat': '8 x -100..100', 'hue': '8 x -24..24',
    },
}
# catalog revision = stable hash of the catalog content plus source snapshots
base_bytes = json.dumps(core, sort_keys=True, separators=(',', ':')).encode('utf-8')
core['catalog_revision'] = hashlib.sha256(base_bytes).hexdigest()
core['sources'] = {
    'looks_c_sha256': hashlib.sha256(looks_src.encode('utf-8')).hexdigest(),
    'looks_h_sha256': hashlib.sha256(looks_h.encode('utf-8')).hexdigest(),
    'feat_c_sha256': hashlib.sha256(feat_src).hexdigest(),
    'pack_sha256': hashlib.sha256(read_bytes(PACK)).hexdigest() if os.path.exists(PACK) else None,
}
os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
with open(OUT, 'w', encoding='utf-8') as f:
    json.dump(core, f, indent=2, sort_keys=False)
    f.write('\n')
print('recipe catalog:', OUT, 'revision', core['catalog_revision'][:16],
      'films', len(films), 'luts', len(builtin_luts), 'pack_resolved', pack_names is not None)
