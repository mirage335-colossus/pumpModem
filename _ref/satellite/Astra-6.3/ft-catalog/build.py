"""Maintainer-only, offline reduction of public FT contest observations.

See README.md for source selection and limitations. Never reads the operator's
logbook. The application has no importer, archive reader or update client.
"""
import argparse
from collections import defaultdict
from datetime import date, timedelta
from hashlib import sha256
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent
START = {2025: date(2025, 8, 30), 2026: date(2026, 8, 29)}
BANDS = ((1800, 2000), (3500, 4000), (7000, 7300), (14000, 14350),
         (21000, 21450), (28000, 29700))
CALL = re.compile(r'([A-Z0-9]{1,2})([0-9])([A-Z]{1,3})')
GRID = re.compile(r'[A-R]{2}[0-9]{2}(?:[A-X]{2})?')


def standard(call):
    match = CALL.fullmatch(call)
    # Avoid special-prefix aliases, tokens, all-digit prefixes, compound
    # calls and expedition/portable suffixes. Never strip a suffix.
    return (match and not match[1].isdigit()
            and not call.startswith(('3D0', 'Q')))


def pack(call):
    # Same mixed radices as third_party/ft8_lib/ft8/message.c pack_basecall.
    # The native catalog test checks every packed key with the real unpacker.
    prefix, digit, suffix = CALL.fullmatch(call).groups()
    alphabet = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ'
    a, b = prefix.rjust(2)
    n = ((' ' + alphabet).index(a) * 36 + alphabet.index(b)) * 10 + int(digit)
    for ch in suffix.ljust(3):
        n = n * 27 + (' ABCDEFGHIJKLMNOPQRSTUVWXYZ').index(ch)
    return 2063592 + 4194304 + n


def locator(grid):
    if grid[:4] == 'RR73' or not GRID.fullmatch(grid):
        return 0
    return 1 + ((ord(grid[0])-65)*18 + ord(grid[1])-65)*100 + int(grid[2:4])


def read_votes(data, year, reporter):
    days = {str(START[year]): 0, str(START[year] + timedelta(days=1)): 1}
    for line in data.splitlines():
        if not line.startswith(b'QSO:') or len(line) > 256 or not line.isascii():
            continue
        fields = line.decode('ascii').upper().split()
        if len(fields) not in (9, 10):
            continue
        _, freq, mode, day, clock, own, qth, call, grid = fields[:9]
        if (own != reporter or own == call or mode != 'DG' or day not in days
                or not re.fullmatch('[0-9]{4}', clock) or int(clock[2:]) >= 60
                or int(clock[:2]) >= 24 or (int(clock[:2]) < 12) != bool(days[day])
                or not freq.isdigit() or not any(lo <= int(freq) <= hi for lo, hi in BANDS)
                or not standard(call) or not locator(grid) or not locator(qth)):
            continue
        yield call, locator(grid), locator(qth)


def read_round(data, month, band):
    # VHFdx first (144 MHz) and second (432 MHz) Wednesday results.
    first = date(2026, month, 1)
    event = first + timedelta(days=(2-first.weekday()) % 7 + (7 if band == 432 else 0))
    pattern = (rf'<a href="/get_log\?month={month}&call=([A-Z0-9]+)&band={band}&year=2026">'
               r'\1</a></td>\s*<td>([A-Za-z0-9]+)</td>\s*<td>([0-9]{1,4})</td>')
    for call, grid, n in re.findall(pattern, data.decode('latin1')):
        square = locator(grid.upper())
        if square and standard(call) and int(n) >= 5:
            yield call, square, event


def reduce_votes(votes, rounds):
    rows = []
    for call, claims in votes.items():
        # One conflicting locator anywhere in this sample disqualifies the
        # call, even if the other grid dominates or is more recent.
        if len(claims) != 1:
            continue
        grid, seasons = next(iter(claims.items()))
        distinct = {observer for reports in seasons.values() for observer, _ in reports}
        dates = rounds.get(call, set())
        last = max(dates) if len({d.month for d in dates}) >= 3 else date.min
        for year in sorted(seasons, reverse=True):
            evidence = seasons[year]
            if (len(distinct) >= 3 and len({o for o, _ in evidence}) >= 2
                    and len({g for _, g in evidence}) >= 2):
                last = max(last, START[year] + timedelta(days=1))
                break
        if last != date.min:
            rows.append((pack(call), grid, (last - date(1970, 1, 1)).days))
    if not rows or len(rows)*8 > 2**20 or len({r[0] for r in rows}) != len(rows):
        raise ValueError('empty, oversize or colliding catalog')
    return sorted(rows)


def generate(root):
    votes = defaultdict(lambda: defaultdict(lambda: defaultdict(set)))
    rounds = defaultdict(set)
    contacts = 0
    files = set()
    for line in (HERE / 'sources.sha256').read_text(encoding='ascii').splitlines():
        digest, name = line.split()
        m = re.fullmatch(r'(2025|2026)/([a-z0-9]{3,10})\.log', name)
        vhf = re.fullmatch(r'vhf/(144|432)-(0[1-9]|1[012])\.html', name)
        if (not m and not vhf) or name in files:
            raise ValueError(name)
        files.add(name)
        with (root / name).open('rb') as handle:
            data = handle.read(1000001)
        if len(data) > 1000000 or sha256(data).hexdigest() != digest:
            raise ValueError(f'input changed: {name}')
        if vhf:
            facts = list(read_round(data, int(vhf[2]), int(vhf[1])))
            if not facts:
                raise ValueError(f'no round data: {name}')
            for call, grid, event in facts:
                votes[call].setdefault(grid, {})
                rounds[call].add(event)
            continue
        year = int(m[1])
        reporter = m[2].upper()
        records = list(read_votes(data, year, reporter))
        if len({qth for _, _, qth in records}) != 1:
            raise ValueError(f'no unique observer location: {name}')
        for call, grid, observer_grid in records:
            votes[call][grid][year].add((reporter, observer_grid))
            contacts += 1
    rows = reduce_votes(votes, rounds)
    print(f'{len(files)} files, {contacts} HF contacts, {sum(map(len, rounds.values()))} VHF/UHF entries, {len(votes)} calls, '
          f'{sum(len(g) > 1 for g in votes.values())} conflicting, {len(rows)} retained, '
          f'{len({r[1] for r in rows})} grids, {len(rows)*8} bytes')
    return '// WW Digi and VHFdx FT activity. See _ref/satellite/Astra-6.3/ft-catalog.\n' + ''.join(
        f'    {{{station}, {grid}, {day}}},\n' for station, grid, day in rows)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    args.output.write_bytes(generate(args.root).encode('ascii'))
