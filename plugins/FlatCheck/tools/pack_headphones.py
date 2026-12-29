#!/usr/bin/env python3
"""Pack every AutoEq "ParametricEQ.txt" into one small file for FlatCheck.

    python pack_headphones.py <AutoEq checkout> <output .bin>

The target each profile was made for is READ from AutoEq's own output, never
assumed from the headphone type:
  * most profiles ship a .csv with a "target" column
  * crinacle's profiles have no .csv, so the target line is read off the graph
    image that AutoEq drew for that profile
Anything that does not clearly match a published target is stored as unknown.

File layout (little endian, then gzip):
  "FCH1"
  u16 sources   { str name, str rig, u8 form }           form 0 in-ear 1 over-ear 2 earbud
  u16 targets   { str name, u8 nBoosts, f32 boost dB... } entry 0 = unknown
  u8  curves    { str name, u16 n, f32 freq[n], f32 dB[n] }
  u16 models    { str name, u8 n, n x profile }           profile 0 = recommended
  profile       { u8 source, u8 target, u8 harmanCurvePair, u8 nBands,
                  nBands x (u8 type, u16 fc, i16 gain*10, u16 q*100) }
  str = u8 length + UTF-8
"""
import bisect, collections, csv, gzip, math, os, re, struct, sys
from concurrent.futures import ProcessPoolExecutor
from urllib.parse import unquote

import numpy as np

GRID = np.geomspace(20, 19900, 160)
FORMS = {'in-ear': 0, 'over-ear': 1, 'earbud': 2}
BASES = ['AutoEq in-ear', 'HMS II.3 AutoEq in-ear', 'Harman over-ear 2018 without bass',
         'HMS II.3 Harman over-ear 2018 without bass',
         'crinacle EARS + 711 Harman over-ear 2018 without bass',
         'JM-1 with Harman treble filter', 'LMG 5128 0.6 without bass',
         'Harman in-ear 2019 without bass', 'HMS II.3 Harman in-ear 2019 without bass']
# Each option is a list of 105 Hz low shelves stacked on the base target.
BOOSTS = [(), (4,), (6,), (6.5,), (8,), (9.5,), (6, 4)]
# AutoEq default target -> the Harman in-ear 2019 version for the same rigs.
HARMAN = {'AutoEq in-ear': 'Harman in-ear 2019 without bass',
          'HMS II.3 AutoEq in-ear': 'HMS II.3 Harman in-ear 2019 without bass'}
LINE = re.compile(r'Filter\s+(\d+):\s+(ON|OFF)\s+(PK|LSC|HSC)\s+Fc\s+([\d.]+)\s+Hz\s+Gain\s+([-\d.]+)\s+dB\s+Q\s+([\d.]+)\s*$')
TYPES = {'PK': 0, 'LSC': 1, 'HSC': 2}


def long(p):
    p = os.path.abspath(p)
    return '\\\\?\\' + p if os.name == 'nt' and not p.startswith('\\\\') else p


def low_shelf(f, gain, fc=105.0, q=0.7, fs=44100.0):
    a = 10 ** (gain / 40); w = 2 * math.pi * fc / fs; c = math.cos(w)
    s = 2 * math.sqrt(a) * math.sin(w) / 2 / q
    b = (a * ((a + 1) - (a - 1) * c + s), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - s))
    d = ((a + 1) + (a - 1) * c + s, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - s)
    z = np.exp(-2j * np.pi * np.asarray(f) / fs)
    return 20 * np.log10(np.abs((b[0] + b[1] * z + b[2] * z * z) / (d[0] + d[1] * z + d[2] * z * z)))


def read_curve(path, column):
    with open(long(path), encoding='utf-8-sig', newline='') as fh:
        rows = list(csv.reader(fh))
    fi, ci = rows[0].index('frequency'), rows[0].index(column)
    rows = [r for r in rows[1:] if len(r) > ci and r[ci]]
    return np.array([float(r[fi]) for r in rows]), np.array([float(r[ci]) for r in rows])


def candidates(root):
    out = []
    for n in BASES:
        f, y = read_curve(os.path.join(root, 'targets', n + '.csv'), 'raw')
        base = np.interp(np.log(GRID), np.log(f), y)
        for b in BOOSTS:
            out.append((n, b, base + sum((low_shelf(GRID, g) for g in b), np.zeros(len(GRID)))))
    return out


def target_from_png(path):
    """Read the thick light-blue "Target" line. Returns grid-line units on GRID (NaN = hidden)."""
    from PIL import Image
    im = np.asarray(Image.open(long(path)).convert('RGB')).astype(int)
    dark = im.sum(axis=2) < 60
    cols = np.where(dark.mean(axis=0) > .6)[0]; rows = np.where(dark.mean(axis=1) > .6)[0]
    x0, x1, y0, y1 = cols.min(), cols.max(), rows.min(), rows.max()
    # left-hand tick marks give the vertical scale
    tick = [y for y in range(y0 + 2, y1 - 1) if dark[y, x0 - 5:x0 - 1].all()]
    ys = [t for i, t in enumerate(tick) if i == 0 or t - tick[i - 1] > 2]
    if len(ys) < 3:
        return None
    px_per_line = (ys[-1] - ys[0]) / (len(ys) - 1)
    blue = (abs(im[:, :, 0] - 123) < 14) & (abs(im[:, :, 1] - 200) < 14) & (abs(im[:, :, 2] - 246) < 12)
    # ignore the legend's sample line
    blue[int(y0 + .70 * (y1 - y0)):, :int(x0 + .16 * (x1 - x0))] = False
    out, tall = np.full(len(GRID), np.nan), np.zeros(len(GRID))
    for i, f in enumerate(GRID):
        x = int(round(x0 + (x1 - x0) * math.log(f / 20) / math.log(1000)))
        if x <= x0 + 1 or x >= x1 - 1:
            continue
        r = np.where(blue[y0:y1, x])[0]
        if len(r) >= 5 and r[-1] - r[0] >= 8:
            out[i] = -(r[0] + r[-1]) / 2 / px_per_line; tall[i] = r[-1] - r[0]
    # Where another line covers an edge the band looks thinner: leave those out.
    seen = tall[tall > 0]
    if len(seen):
        out[tall < np.bincount(seen.astype(int)).argmax()] = np.nan
    return out


def best_match(curve, cands, tolerance, part=90):
    ok = ~np.isnan(curve)
    if ok.sum() < 50 or ok[:45].sum() < 12:
        return 0, 99.0, 0.0
    scored = []
    for i, (_, _, c) in enumerate(cands):
        d = (curve - c)[ok]
        d = np.abs(d - np.median(d))
        scored.append((float(np.percentile(d, part)), i))
    scored.sort()
    err, i = scored[0]
    return (i + 1 if err < tolerance and scored[1][0] > 2 * err else 0), err, scored[1][0]


_c = None


def work(job):
    global _c
    root, d, txt, data = job
    if _c is None:
        _c = candidates(root)
    bands = []
    with open(long(os.path.join(root, 'results', d, txt)), encoding='utf-8-sig') as fh:
        for line in fh.read().splitlines():
            if line.startswith('Filter'):
                m = LINE.match(line)
                if not m:
                    raise ValueError(f'{d}: cannot read "{line}"')
                if m[2] == 'ON':
                    bands.append((TYPES[m[3]], float(m[4]), float(m[5]), float(m[6])))
            elif line.strip() and not line.startswith('Preamp:'):
                raise ValueError(f'{d}: unexpected line "{line}"')
    how, hit = 'none', (0, 99.0, 0.0)
    if data:
        p = os.path.join(root, 'results', d, data)
        if data.endswith('.csv'):
            f, y = read_curve(p, 'target')
            hit = best_match(np.interp(np.log(GRID), np.log(f), y), _c, 0.15); how = 'csv'
        else:
            y = target_from_png(p); how = 'png'
            if y is not None:
                # grid lines are 2, 2.5, 5 or 10 dB apart; only the true scale can fit
                hit = min((best_match(y * s, _c, 0.15, 75) for s in (2, 2.5, 5, 10)), key=lambda h: h[1])
    return d, bands, hit, how


def text(s):
    b = s.encode('utf-8')
    assert len(b) < 256, s
    return struct.pack('<B', len(b)) + b


def main(root, out):
    results = os.path.join(root, 'results')
    jobs = []
    for d, _, files in os.walk(long(results)):
        t = [f for f in files if f.endswith('ParametricEQ.txt')]
        if t:
            rel = os.path.relpath(d, long(results)).replace('\\', '/')
            data = [f for f in files if f.endswith('.csv')] or [f for f in files if f.endswith('.png')]
            jobs.append((root, rel, t[0], data[0] if data else None))
    jobs.sort(key=lambda j: j[1])

    with ProcessPoolExecutor(2) as ex:
        done = {r[0]: r for r in ex.map(work, jobs, chunksize=60)}

    entries = [m for m in (re.match(r'- \[(.+)\]\(\./(.+)\)', l) for l in
                           open(os.path.join(results, 'README.md'), encoding='utf-8')) if m]
    lower = {d.lower(): d for d in done}
    recommended = collections.OrderedDict((m[1], lower[unquote(m[2]).lower()]) for m in entries)
    by_name = collections.defaultdict(list)
    for d in done:
        by_name[d.rsplit('/', 1)[1].lower()].append(d)

    used, taken, models = set(), set(recommended.values()), []
    for name, first in recommended.items():
        # Same model from other measurers. Two names can differ only by capitals, so
        # nothing is listed twice and no model takes another one's recommendation.
        group = [first] + sorted(x for x in by_name[first.rsplit('/', 1)[1].lower()]
                                 if x not in taken and x not in used)
        used.update(group); models.append((name, group))
    for key, ds in by_name.items():           # models the README leaves out
        rest = [d for d in ds if d not in used]
        if rest:
            models.append((rest[0].rsplit('/', 1)[1], sorted(rest)))
            print('not in README:', rest)

    cands = candidates(root)
    use = sorted({r[2][0] for r in done.values()} - {0})
    tindex = {0: 0, **{t: i + 1 for i, t in enumerate(use)}}
    groups = sorted({d.rsplit('/', 1)[0] for d in done})
    curves = list(HARMAN) + list(HARMAN.values())

    b = bytearray(b'FCH1')
    b += struct.pack('<H', len(groups))
    for g in groups:
        src, rigform = g.split('/')
        form = next(k for k in FORMS if rigform.endswith(k))
        b += text(src) + text(rigform[:-len(form)].strip()) + struct.pack('<B', FORMS[form])
    b += struct.pack('<H', len(use) + 1) + text('unknown') + b'\0'
    for t in use:
        n, boost, _ = cands[t - 1]
        b += text(n) + struct.pack('<B', len(boost)) + b''.join(struct.pack('<f', x) for x in boost)
    b += struct.pack('<B', len(curves))
    for n in curves:
        f, y = read_curve(os.path.join(root, 'targets', n + '.csv'), 'raw')
        b += text(n) + struct.pack('<H', len(f)) + f.astype('<f4').tobytes() + y.astype('<f4').tobytes()
    b += struct.pack('<H', len(models))
    harman_ok = 0
    for name, group in models:
        b += text(name) + struct.pack('<B', len(group))
        for d in group:
            _, bands, (t, _, _), _ = done[d]
            g = d.rsplit('/', 1)[0]
            pair = 0
            # In-ears only, and only where the profile's own target has a Harman 2019 twin.
            if t and g.endswith('in-ear') and cands[t - 1][0] in HARMAN:
                pair = 1 + list(HARMAN).index(cands[t - 1][0]); harman_ok += 1
            b += struct.pack('<4B', groups.index(g), tindex[t], pair, len(bands))
            for ty, fc, gain, q in bands:
                assert round(fc) == fc and abs(gain * 10 - round(gain * 10)) < 1e-6 and abs(q * 100 - round(q * 100)) < 1e-6
                b += struct.pack('<BHhH', ty, int(fc), round(gain * 10), round(q * 100))
    with open(long(out), 'wb') as fh:
        fh.write(gzip.compress(bytes(b), 9, mtime=0))

    print(f'{len(done)} profiles, {len(recommended)} recommended, {len(models)} models, '
          f'{len(b)} bytes raw, {os.path.getsize(long(out))} packed, {harman_ok} offer Harman IEM 2019')
    print('bands per profile:', dict(collections.Counter(len(r[1]) for r in done.values())))
    table = collections.defaultdict(collections.Counter)
    worst = collections.defaultdict(float)
    for d, _, (t, err, _), how in done.values():
        k = 'UNKNOWN' if not t else cands[t - 1][0] + ' +' + '+'.join(map(str, cands[t - 1][1] or (0,)))
        table[d.rsplit('/', 1)[0] + ' [' + how + ']'][k] += 1
        if t:
            worst[how] = max(worst[how], err)
    for g in sorted(table):
        print(f'  {g}: {dict(table[g])}')
    print('largest accepted mismatch, dB:', dict(worst))
    for d, _, (t, err, second), how in done.values():
        if not t:
            print(f'  unknown target: {d} [{how}] best {err:.2f} next {second:.2f}')


if __name__ == '__main__':
    main(*sys.argv[1:3])
