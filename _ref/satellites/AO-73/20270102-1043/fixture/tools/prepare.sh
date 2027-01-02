#!/usr/bin/env bash
# From repository root. Slice complete web packets by time, never by signal content.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
exec python3 - "$here" "$@" <<'PY'
from pathlib import Path
from tempfile import TemporaryDirectory
import csv, hashlib, math, os, re, subprocess, sys

if len(sys.argv) != 8:
    sys.exit('Usage: prepare.sh SITE SOURCE.{s16,adpcm} START_UNIX END_UNIX CUT_EXCLUSIVE_UNIX raw|SHIFT_HZ')
_, here, site, source, start, end, cutoff, variant = sys.argv
here, source = Path(here), Path(source)
out = Path(os.environ.get('AO73_WORK', 'local-evidence/ao73-20270102'))
geometry = Path(os.environ.get('AO73_GEOMETRY', here.parent / 'geometry'))
response = Path('_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv')
if not re.fullmatch('[A-Za-z0-9_-]+',site) or source.suffix not in ('.s16','.adpcm'):
    sys.exit('invalid site or source format')
if variant != 'raw' and not re.fullmatch(r'[+-]?[0-9]+(?:\.[0-9]+)?',variant):
    sys.exit('invalid shift')
if not (all(math.isfinite(float(x)) for x in (start,end,cutoff)) and float(start)<float(end)<=float(cutoff)):
    sys.exit('invalid requested interval')
dest = out/'trials'/f'{site}-{variant}'
dest.parent.mkdir(parents=True,exist_ok=True)
if dest.exists():
    sys.exit(f'destination already exists: {dest}')
def digest(path):
    with path.open('rb') as f:
        h=hashlib.sha256()
        for chunk in iter(lambda:f.read(1024*1024),b''):
            h.update(chunk)
    print(h.hexdigest(),path.name,flush=True)
with TemporaryDirectory(prefix='.prepare-',dir=dest.parent) as d:
    work = Path(d)
    (work/'session.txt').write_bytes((here/'session.txt').read_bytes())
    orbit=geometry/f'{site}.orbit'
    with (geometry/'fresh.csv').open() as f:
        row=next((r for r in csv.DictReader(f) if r['site']==site),None)
    if row is None or not math.isfinite(float(row['boundary_UTC'])):
        sys.exit('missing qualified local end')
    (work/'source.orbit').write_bytes(orbit.read_bytes())
    (work/'source.acquisition').write_bytes((geometry/f'{site}.acquisition').read_bytes())
    last=packets=0
    stop_ms=float(cutoff)*1000
    with source.with_suffix('.tsv').open('rb') as table, (work/'source.tsv').open('wb') as selected:
        for line in table:
            ms,cursor,dial=map(int,line.split())
            if ms>=stop_ms:
                break
            if cursor<=last or dial!=145947000 or (source.suffix=='.s16' and cursor%2):
                sys.exit('invalid packet map')
            last=cursor
            packets+=1
            selected.write(line)
        else:
            sys.exit('recording has not reached the exclusive cutoff')
    if packets<100:
        sys.exit('too few packets')
    copy=work/('source'+source.suffix)
    with source.open('rb') as audio, copy.open('wb') as selected:
        remaining=last
        while remaining:
            chunk=audio.read(min(remaining,1024*1024))
            if not chunk:
                sys.exit('audio shorter than packet map')
            selected.write(chunk)
            remaining-=len(chunk)
    print('site',site,'source',source.name,'UTC',start,end,'through_exclusive',cutoff,'packets',packets,
          'bytes',last,'pass_end_utc',row['boundary_UTC'],'variant',variant,flush=True)
    for path in (copy,work/'source.tsv',work/'source.orbit',work/'source.acquisition'):
        digest(path)
    flags=[] if variant=='raw' else ['--tracking-if', response, variant]
    subprocess.run([here/'build_raw_live',*flags,work,work/'output',start,end],
                   env=dict(os.environ,AO73_PASS_END_UTC=row['boundary_UTC']),check=True)
    for name in ('session.txt','capture.tsv','capture.f32le'):
        digest(work/'output'/name)
    (work/'output').rename(dest)
PY
