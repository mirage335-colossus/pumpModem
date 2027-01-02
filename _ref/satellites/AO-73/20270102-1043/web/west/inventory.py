"""Validate AO-73 transport framing and summarize packet clocks. No audio decoding."""
from datetime import datetime, timezone
from pathlib import Path
import sys

# GUI playback start plus 286.720 s, in Unix milliseconds.
START_MS, END_MS = 1798887088128, 1798887374848


def utc(ms):
    return datetime.fromtimestamp(ms // 1000, timezone.utc).strftime('%H:%M:%S') + f'.{ms % 1000:03}'


def byte_counts(root):
    # Allow the exact original S16 file or the repository's 64 MiB parts.
    files = {}
    for directory in ('.',):
        for p in (root / directory).glob('*'):
            if p.suffix in ('.s16', '.adpcm'):
                files[p] = p.stat().st_size
                if p.suffix == '.adpcm':
                    with p.open('rb') as f:
                        while block := f.read(1009):
                            if len(block) >= 8 and (block[:4] != b'SYNC' or block[4] > 88):
                                raise ValueError(f'Invalid ADPCM reset header at {f.tell() - len(block)} in {p}')
        for p in (root / directory).glob('*.s16.00'):
            original = p.with_suffix('')
            parts = sorted(p.parent.glob(original.name + '.*'))
            if original in files or any(part.name != f'{original.name}.{i:02d}'
                                        for i, part in enumerate(parts)):
                raise ValueError(f'Ambiguous parts for {original}')
            files[original] = sum(part.stat().st_size for part in parts)
    if not files:
        raise ValueError('No recordings found')
    return sorted(files.items())


def inventory(root):
    for path, size in byte_counts(root):
        last_ms = last_bytes = max_gap = tx_gap = 0
        origins = []
        tx_origins = []
        with path.with_suffix('.tsv').open() as rows:
            for row in rows:
                ms, cursor, dial = map(int, row.split())
                if ms < last_ms or cursor <= last_bytes or dial != 145947000:
                    raise ValueError(f'Bad packet time, cursor or dial at {ms} in {path}')
                if last_ms:
                    max_gap = max(max_gap, ms - last_ms)
                    if last_ms < END_MS and ms > START_MS:
                        tx_gap = max(tx_gap, ms - last_ms)
                else:
                    first = ms
                if path.suffix == '.s16':
                    if cursor % 2:
                        raise ValueError(f'Incomplete PCM sample at {ms} in {path}')
                    samples = cursor // 2
                else:
                    blocks, extra = divmod(cursor, 1009)
                    samples = (blocks * 1001 + max(0, extra - 8)) * 2
                origins.append(ms * .001 - samples / 48000)
                if START_MS <= ms < END_MS:
                    tx_origins.append(origins[-1])
                last_ms, last_bytes = ms, cursor
        if last_bytes != size:
            raise ValueError(f'Final packet cursor mismatch in {path}')
        if not origins:
            continue
        origins.sort()
        low, high = origins[len(origins) // 100], origins[99 * len(origins) // 100]
        tx_clock = ('-', '-', '-')
        if tx_origins:
            n = len(tx_origins)
            ordered = sorted(tx_origins)
            tx_clock = (str(n), f'{ordered[n // 100]:.6f}',
                        f'{ordered[99 * n // 100] - ordered[n // 100]:.6f}')
        yield (path.relative_to(root), len(origins), last_bytes, utc(first), utc(last_ms),
               max_gap, tx_gap if first <= START_MS and last_ms >= END_MS else '-',
               f'{low:.6f}', f'{high - low:.6f}', f'{samples / 48000:.6f}', *tx_clock)


if __name__ == '__main__':
    print('audio', 'packets', 'bytes', 'first_arrival_UTC', 'last_arrival_UTC',
          'max_arrival_gap_ms', 'tx_bracket_max_gap_ms', 'p01_origin_unix_s',
          'p99_minus_p01_s', 'represented_s', 'tx_packets', 'tx_p01_origin_unix_s',
          'tx_p99_minus_p01_s', sep='\t')
    for row in inventory(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent):
        print(*row, sep='\t')
