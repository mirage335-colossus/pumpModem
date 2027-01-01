"""Re-run native trials, check results, and summarize recorded decisions. No DSP."""
import argparse
import csv
import hashlib
from pathlib import Path
import re
import subprocess

here = Path(__file__).resolve().parent
replay = here.parent / 'replay'
native = ('mode center_hz added_db seed shift_s block first_offset_s raw_rms '
          'initial strong quiet_strong control_hits messages delivery_key strong_at_delivery '
          'ranked finish result frontend_wall_s wall_s cpu_s selected_hex').split()
columns = ['case', 'site', 'requested_hz', *native, 'correct', 'wrong']
fields = ['case', 'slot', 'key', 'positions', 'scheduled', 'correct', 'wrong', 'vetoed']
skip = {'frontend_wall_s', 'wall_s', 'cpu_s'}


def table(path):
    with path.open() as f:
        return list(csv.DictReader(f, delimiter='\t'))


def write(path, keys, rows):
    with path.open('w') as out:
        w = csv.DictWriter(out, fieldnames=keys, delimiter='\t', lineterminator='\n')
        w.writeheader()
        w.writerows(rows)


def selected(s, ref):
    if not re.fullmatch(r'(?:--|[0-9a-f]{2}){150}', s):
        raise ValueError('wrong selection mask')
    hits = [int(s[i:i+2], 16) == ref[i//2] for i in range(0, len(s), 2) if s[i] != '-']
    return hits.count(True), hits.count(False)


def scheduled(name, path, ref):
    """First scan only, including wrong strong decisions. No fit or repeat merging."""
    by_key = {}
    for r in table(path):
        if r['stage'] not in ('scheduled', 'quiet'):
            continue
        group = by_key.setdefault(int(r['key']), [])
        if int(r['lane']) != len(group):
            raise ValueError('lane order')
        group.append(r)
    if list(by_key) != list(range(1798801514, 1798801898, 4)):
        raise ValueError('incomplete trace')
    for slot, (key, rows) in enumerate(by_key.items(), 1):
        pos = [int(r['position']) for r in rows]
        if len(pos) != 4:
            raise ValueError('incomplete field')
        take = [r['strong'] == '1' and r['veto'] == '0' for r in rows]
        values = [int(r['value']) for r in rows]
        mask = ''.join(f'{v:02x}' if ok else '--' for v, ok in zip(values, take))
        good = [v == ref[p] for p, v, ok in zip(pos, values, take) if p >= 0 and ok]
        where = ','.join(map(str, pos)) if pos[0] >= 0 else 'quiet'
        yield dict(zip(fields, [name, slot, key, where, mask, good.count(True), good.count(False),
                               sum(int(r['veto']) for r in rows)], strict=True))


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('scratch', type=Path, help='directory for generated files')
    cli.add_argument('--run', type=Path, help='native binary to run, otherwise read .out and .trace')
    cli.add_argument('--inputs', type=Path, help='directory containing SITE.f32 files')
    cli.add_argument('--case', action='append', help='exact case name, repeatable')
    args = cli.parse_args()
    folder = args.scratch.resolve()
    folder.mkdir(parents=True, exist_ok=True)
    if folder == here:
        cli.error('use a separate scratch directory')
    inputs = args.inputs or folder
    expected = table(here / 'trials.tsv')
    if args.case:
        expected = [r for r in expected if r['case'] in args.case]
        if len(expected) != len(set(args.case)):
            cli.error('case missing or duplicate')
    verified = set()
    for r in expected:
        name, site = r['case'], r['site']
        if not re.fullmatch(r'[\w-]+', name):
            raise ValueError('case name')
        if args.run:
            raw = inputs / (site + '.f32')
            if site not in verified:
                hashes = {fn: digest for digest, fn in
                          (s.split() for s in (here / 'inputs.sha256').read_text().splitlines())}
                if hashlib.sha256(raw.read_bytes()).hexdigest() != hashes[raw.name]:
                    raise ValueError(f'input digest mismatch for {site}')
                verified.add(site)
            cmd = [args.run.resolve(), raw, r['mode'], r['requested_hz'], r['added_db'],
                   r['seed'], r['shift_s'], r['block'], r['first_offset_s'], folder / (name + '.trace')]
            print('Running', name, flush=True)
            with (folder / (name + '.out')).open('w') as out:
                subprocess.run(cmd, stdout=out, check=True)
    # All native runs are over before the scorer accesses the known word.
    ref = [int(r['verified_word']) for r in table(replay / 'positions.tsv')]
    results, keys, changes = [], [], []
    for r in expected:
        name = r['case']
        values = (folder / (name + '.out')).read_text().strip().split('\t')
        row = dict(zip(native, values, strict=True))
        right, wrong = selected(row['selected_hex'], ref)
        if right + wrong != int(row['strong']):
            raise ValueError('strong count')
        row.update(case=name, site=r['site'], requested_hz=r['requested_hz'],
                   correct=str(right), wrong=str(wrong))
        results.append(row)
        if row['added_db'] == 'clean' and row['shift_s'] == '0':
            keys.extend(scheduled(name, folder / (name + '.trace'), ref))
        changes.extend((name, k) for k in columns if k not in skip and row[k] != r[k])
    write(folder / 'trials.tsv', columns, results)
    write(folder / 'fields.tsv', fields, keys)
    wanted = {r['case'] for r in expected}
    if [r for r in table(here / 'fields.tsv') if r['case'] in wanted] != table(folder / 'fields.tsv'):
        changes.append(('fields', 'scheduled decisions'))
    if changes:
        raise SystemExit(f'Inspect {len(changes)} differences, starting with {changes[:5]}')
    print(f'Matched {len(results)} trials and {len(keys)} keys, excluding timing costs.')


if __name__ == '__main__':
    main()
