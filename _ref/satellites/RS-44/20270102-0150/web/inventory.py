"""Report packet transport metadata only. No audio decoding or modem decisions."""
from pathlib import Path
import sys
from datetime import datetime, timezone

def hms(t):
    return datetime.fromtimestamp(t, timezone.utc).strftime('%H:%M:%S.%f')[:-3]

def inventory(root):
    for path in sorted(root.rglob('*.adpcm')):
        if path.is_symlink():
            continue
        prev_ms = prev_bytes = gap = 0
        origins = []
        for line in path.with_suffix('.tsv').read_text().splitlines():
            ms, cursor, dial = map(int, line.split())
            if ms < prev_ms or cursor <= prev_bytes or dial != 435622000:
                raise ValueError(f'Bad timestamp, cursor or dial in {path} at {ms}')
            if prev_ms:
                gap = max(ms - prev_ms, gap)
            else:
                first = ms
            blocks, remainder = divmod(cursor, 1009)
            samples = (blocks * 1001 + max(0, remainder - 8)) * 2
            origins.append(ms * .001 - samples / 48000)
            prev_ms, prev_bytes = ms, cursor
        if not origins:
            if path.stat().st_size:
                raise ValueError(f'Missing timing in {path}')
            continue
        if cursor != path.stat().st_size:
            raise ValueError(f'Cursor mismatch at {path}')
        origins.sort()
        low, high = origins[len(origins)//100], origins[99 * len(origins)//100]
        yield (path.name, len(origins), cursor, hms(first/1000), hms(ms/1000),
               gap, f'{low:.6f}', f'{high-low:.6f}', f'{samples/48000:.6f}')

if __name__ == '__main__':
    print('audio','packets','bytes','first_arrival_UTC','last_arrival_UTC',
          'max_arrival_gap_ms','p01_origin_unix_s','p99_minus_p01_s','represented_s',sep='\t')
    for row in inventory(Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent):
        print(*row,sep='\t')
