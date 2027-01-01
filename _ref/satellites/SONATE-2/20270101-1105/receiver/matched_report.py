"""Run the native experiments or tabulate existing output. No signal processing."""
import argparse
from collections import defaultdict
import csv
import hashlib
from pathlib import Path
import subprocess

here = Path(__file__).resolve().parent
source = here.parent / 'replay'
methods = ('centered', 'reference', 'matched')
# Two cohorts. A few repeated cases verify unchanged broad pilot results.
runs = [('blind', 7100, db, 0) for db in (0, 9, 12)]
runs += [('blind', 0, 0, shift) for shift in (0, 1100)]
runs += [('blind', seed, db, shift) for seed in range(7101, 7104)
         for db, shift in ((9, 0), (12, 0), (15, 0), (12, 1100))]
runs += [('cohort', 0, 0, shift) for shift in (0, 1100)]
runs += [('cohort', 7101, 12, 0)]
runs += [('cohort', seed, db, shift) for seed in range(7111, 7114)
         for db, shift in ((12, 0), (13, 0), (14, 0), (15, 0), (12, 1100))]


def case_path(case):
    return scratch / ('-'.join(map(str, case)) + '.tsv')


def run(raw):
    if hashlib.sha256(raw.read_bytes()).hexdigest() != (
            'e24d2e1f8cea4bb055d34a2649c7c5c88c298d5054995462e745b8704b0a681f'):
        raise ValueError('requires the archived full-window Alamogordo IF input')
    for case in runs:
        mode, seed, db, shift = case
        args = [scratch / 'matched_blind', raw, str(seed), str(db), str(shift)]
        if mode == 'cohort':
            args.append('fit')
        with case_path(case).open('w') as out:
            subprocess.run(args, stdout=out, check=True)
    for mode, name in (('develop', 'dev'), ('1500', 'test')):
        with (scratch / f'{name}.tsv').open('w') as out:
            subprocess.run([scratch / 'matched', raw, source / 'NM-stream.txt',
                            source / 'positions.tsv', mode], stdout=out, check=True)


def conditional(writer):
    writer.writerow('split seed added_dB method deviation_Hz lanes top1 top10'.split())
    for split, name, fields in (('development', 'dev', 14), ('holdout', 'test', 13)):
        groups = defaultdict(list)
        with (scratch / f'{name}.tsv').open() as handle:
            for row in csv.DictReader(handle, delimiter='\t'):
                key = tuple(row[k] for k in ('seed', 'added_dB', 'method', 'deviation_Hz'))
                ranks = [int(row[f'rank{i}']) for i in range(4)]
                if ranks.count(1) != int(row['correct']):
                    raise ValueError('ranking inconsistent')
                groups[key].extend(ranks)
        for key, ranks in groups.items():
            if len(ranks) != 4 * fields:
                raise ValueError('incomplete field set')
            writer.writerow([split, *key, len(ranks), ranks.count(1), sum(r <= 10 for r in ranks)])


def sides(writer):
    # Count paired outcomes in bit order (both bands, upper, lower).
    writer.writerow(['seed', 'added_dB', 'shift_ms', *(f'correct_{i:03b}' for i in range(8))])
    groups = defaultdict(dict)
    with (scratch / 'test.tsv').open() as handle:
        for row in csv.DictReader(handle, delimiter='\t'):
            name = row['method'].removesuffix('-late')
            if name not in ('reference', 'upper', 'lower'):
                continue
            case = row['seed'], row['added_dB'], 1100 if row['method'].endswith('-late') else 0
            group = groups[case].setdefault(row['key'], {})
            if name in group:
                raise ValueError('duplicate projection')
            group[name] = [int(row[f'rank{i}']) == 1 for i in range(4)]
    if len(groups) != 38:
        raise ValueError('incomplete sideband study')
    fields = set(next(iter(groups.values())))
    for key, rows in groups.items():
        if len(fields) != 13 or set(rows) != fields:
            raise ValueError('unpaired fields')
        counts = [0] * 8
        for x in rows.values():
            for both, upper, lower in zip(x['reference'], x['upper'], x['lower']):
                counts[4 * both + 2 * upper + lower] += 1
        writer.writerow([*key, *counts])


def blind(writer):
    with (source / 'positions.tsv').open() as handle:
        truth = {int(r['position']): int(r['verified_word'])
                 for r in csv.DictReader(handle, delimiter='\t')}
    writer.writerow(('seed added_dB shift_ms acquisition fit_anchors slope_ppm tone_Hz '
                     'active_pass quiet_pass method distinct correct wrong first54_correct '
                     'verified_prefix prefix_wrong message_hex').split())
    seen = {}
    for case in runs:
        mode, seed, db, shift = case
        lines = case_path(case).read_text().splitlines()
        if len(lines) != (199 if mode == 'cohort' else 99):
            raise ValueError(f'incomplete trial {case}')
        identity = (seed, db, shift)
        if identity in seen and seen[identity] != lines[:99]:
            raise ValueError('broad run changed during fit comparison')
        for fit in range(1 + int(mode == 'cohort')):
            if not fit and identity in seen:
                continue
            if fit:
                _, support, _, slope, hz = lines[99].split('\t')
                slope = f'{float(slope) / .012:.2f}' if int(support) else '-'
                if not int(support):
                    hz = '-'
            else:
                support = slope = hz = '-'
                seen[identity] = lines[:99]
            block = lines[100:] if fit else lines[:99]
            passed = [0, 0]
            for line in block[:96]:
                _, _, active, _, _, vote, ratio = line.split('\t')
                if float(vote) >= (32 if fit else 50) and float(ratio) >= 1.2:
                    passed[int(active)] += 1
            for method, summary in zip(methods, block[96:]):
                _, name, n, end, msg, values = summary.split('\t')
                choices = [tuple(map(int, pair.split('='))) for pair in values.split(',') if pair]
                good = [v == truth[i] for i, v in choices]
                if (method != name or len(dict(choices)) != len(good) or len(good) != int(n)
                        or not 0 <= int(end) <= len(good)):
                    raise ValueError('inconsistent decision table')
                writer.writerow([seed, db if seed else 'clean', shift, 'fit' if fit else 'broad',
                                 support, slope, hz, passed[1], passed[0], name, n, sum(good),
                                 good.count(False), sum(good[:54]) if len(good) >= 54 else '-',
                                 end, good[:int(end)].count(False) if int(end) else '-', msg])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scratch', type=Path)
    parser.add_argument('--run', type=Path, metavar='IF.f32le', help='first regenerate all native trials')
    args = parser.parse_args()
    scratch = args.scratch.resolve()
    if args.run:
        run(args.run.resolve())
    for report in (conditional, sides, blind):
        with (scratch / f'matched_{report.__name__}.tsv').open('w') as out:
            report(csv.writer(out, delimiter='\t', lineterminator='\n'))
