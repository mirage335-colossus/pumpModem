#!/usr/bin/env python3
"""30-rbn-occupancy.py -- descriptive statistics of Reverse Beacon Network (RBN)
CW spots: reported SNR, reported speed, and how many distinct CW stations are
spotted per kHz (contest crowding).

MEASURED-DATA ANALYSIS (not theory).  Python stdlib only.  Run with:
    python3 -I 30-rbn-occupancy.py <RBN daily zip> [<RBN daily zip> ...]
RBN daily archives are re-obtainable from
    https://data.reversebeacon.net/rbn_history/YYYYMMDD.zip
(columns: callsign(spotter),de_pfx,de_cont,freq(kHz),band,dx,dx_pfx,dx_cont,
 mode,db,date,speed,tx_mode).  The archives are not stored in the repository.

What the numbers mean (limits that matter for interpretation):
  * RBN skimmers (CW Skimmer / SkimServ by VE3NEA) spot mostly stations that
    call CQ or send beacon IDs, not search-and-pounce callers or pile-up
    callers, so spotted-station counts are a LOWER bound on signals present.
  * 'db' is CW Skimmer's SNR: signal power in a ~50 Hz filter over noise power
    scaled to 500 Hz (VE3NEA via N4ZR, RBN blog, 5 Mar 2014).  To express it in
    the 2500 Hz reference bandwidth subtract 10*log10(2500/500) = 7.0 dB.
    The smallest reported values are a joint property of the decoder, its
    spot-validation rules and site noise, not a pure physical threshold.
  * Frequencies are reported to 0.1 kHz, so spacings below 100 Hz are
    quantised.
  * 'Global union' counts merge hundreds of skimmers world-wide; no single
    receiver hears all of them.  'Single skimmer' counts are what one
    well-equipped site decoded.
"""
import csv
import io
import sys
import zipfile
from collections import defaultdict

BANDS = {  # CW sub-bands examined (kHz); generous, covers contest spill-over
    '80m': (3500.0, 3600.0),
    '40m': (7000.0, 7060.0),
    '20m': (14000.0, 14070.0),
    '15m': (21000.0, 21070.0),
}
WINDOW_MIN = 10  # minutes per occupancy window


def pct(sorted_vals, p):
    if not sorted_vals:
        return float('nan')
    k = (len(sorted_vals) - 1) * p / 100.0
    lo = int(k)
    hi = min(lo + 1, len(sorted_vals) - 1)
    return sorted_vals[lo] + (sorted_vals[hi] - sorted_vals[lo]) * (k - lo)


def load(path):
    z = zipfile.ZipFile(path)
    name = z.namelist()[0]
    rows = []
    with z.open(name) as f:
        r = csv.reader(io.TextIOWrapper(f, encoding='utf-8', errors='replace'))
        header = next(r)
        idx = {h: i for i, h in enumerate(header)}
        for row in r:
            try:
                if row[idx['tx_mode']] != 'CW':
                    continue
                fr = float(row[idx['freq']])
                db = int(row[idx['db']])
                sp = int(row[idx['speed']]) if row[idx['speed']] else -1
                t = row[idx['date']]  # 'YYYY-MM-DD HH:MM:SS'
                minute = int(t[11:13]) * 60 + int(t[14:16])
                rows.append((row[idx['callsign']], fr, row[idx['band']],
                             row[idx['dx']], row[idx['mode']], db, minute, sp))
            except (ValueError, IndexError, KeyError):
                continue
    return name, rows


def summarise(path):
    name, rows = load(path)
    print('=' * 78)
    print('file:', name, ' CW spots:', len(rows))
    print('spots per second (24 h mean): %.1f' % (len(rows) / 86400.0))
    print('distinct spotted CW stations: %d' % len({r[3] for r in rows}))
    print('distinct skimmers: %d' % len({r[0] for r in rows}))

    dbs = sorted(r[5] for r in rows)
    print('\nreported SNR (dB, CW Skimmer 500 Hz reference) percentiles:')
    print('  ' + '  '.join('p%g=%d' % (p, round(pct(dbs, p)))
                           for p in (0, 1, 5, 10, 25, 50, 75, 90, 99, 100)))
    low = defaultdict(int)
    for d in dbs:
        if d <= 10:
            low[d] += 1
    print('  counts at low SNR: ' + ', '.join('%d dB:%d' % (k, low[k])
                                             for k in sorted(low)))
    # per-skimmer 1st percentile SNR (decode floor proxy) for busy skimmers
    per = defaultdict(list)
    for r in rows:
        per[r[0]].append(r[5])
    floors = sorted(pct(sorted(v), 1) for v in per.values() if len(v) >= 2000)
    if floors:
        print('  per-skimmer 1st-percentile SNR, skimmers with >=2000 spots '
              '(n=%d): median %.1f, range %.0f..%.0f dB'
              % (len(floors), pct(floors, 50), floors[0], floors[-1]))

    sps = sorted(r[7] for r in rows if r[7] > 0)
    print('\nreported speed (WPM) percentiles:')
    print('  ' + '  '.join('p%g=%d' % (p, round(pct(sps, p)))
                           for p in (1, 5, 10, 25, 50, 75, 90, 95, 99)))

    for band, (f0, f1) in BANDS.items():
        b = [r for r in rows if r[2] == band and f0 <= r[1] < f1]
        if not b:
            continue
        print('\n--- %s, %.0f-%.0f kHz: %d spots' % (band, f0, f1, len(b)))
        # global union: distinct calls per (window, 1-kHz bin)
        win = defaultdict(lambda: defaultdict(set))
        for r in b:
            w = r[6] // WINDOW_MIN
            win[w][int(r[1])].add(r[3])
        best_w = max(win, key=lambda w: len(set().union(*win[w].values())))
        calls_best = set().union(*win[best_w].values())
        per_bin = sorted((len(s) for s in win[best_w].values()), reverse=True)
        print('  global union, busiest %d-min window (UTC %02d:%02d): '
              '%d distinct calls in %d kHz = %.1f per kHz; '
              'busiest 1-kHz bins: %s'
              % (WINDOW_MIN, best_w * WINDOW_MIN // 60, best_w * WINDOW_MIN % 60,
                 len(calls_best), int(f1 - f0), len(calls_best) / (f1 - f0),
                 per_bin[:5]))
        # single skimmer with most spots on this band
        cnt = defaultdict(int)
        for r in b:
            cnt[r[0]] += 1
        sk = max(cnt, key=cnt.get)
        sb = [r for r in b if r[0] == sk]
        swin = defaultdict(dict)
        for r in sb:
            swin[r[6] // WINDOW_MIN].setdefault(r[3], []).append(r[1])
        bw = max(swin, key=lambda w: len(swin[w]))
        freqs = sorted(sorted(v)[len(v) // 2] for v in swin[bw].values())
        gaps = sorted((freqs[i + 1] - freqs[i]) * 1000.0
                      for i in range(len(freqs) - 1))
        span = (freqs[-1] - freqs[0]) if len(freqs) > 1 else 0.0
        dens = len(freqs) / span if span > 0 else float('nan')
        # densest 5-kHz stretch
        best5 = 0
        for i in range(len(freqs)):
            j = i
            while j < len(freqs) and freqs[j] - freqs[i] < 5.0:
                j += 1
            best5 = max(best5, j - i)
        print('  single skimmer %s (%d spots on band): busiest window UTC '
              '%02d:%02d, %d distinct calls over %.1f kHz = %.1f per kHz; '
              'densest 5 kHz holds %d (%.1f per kHz)'
              % (sk, len(sb), bw * WINDOW_MIN // 60, bw * WINDOW_MIN % 60,
                 len(freqs), span, dens, best5, best5 / 5.0))
        if gaps:
            print('    nearest-neighbour spacing of spotted calls (Hz): '
                  'p10=%.0f p25=%.0f median=%.0f p75=%.0f; share <=200 Hz: '
                  '%.0f%%; share <=500 Hz: %.0f%%'
                  % (pct(gaps, 10), pct(gaps, 25), pct(gaps, 50), pct(gaps, 75),
                     100.0 * sum(g <= 200.0 for g in gaps) / len(gaps),
                     100.0 * sum(g <= 500.0 for g in gaps) / len(gaps)))


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for p in sys.argv[1:]:
        summarise(p)
