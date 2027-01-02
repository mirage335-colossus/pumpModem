"""Bind the measurements to the exact bytes consumed, excluding later recording tails."""
import hashlib,sys,csv
from pathlib import Path

here=Path(__file__).resolve().parent
data,audio,geometry=map(Path,sys.argv[1:])
def digest(paths,n):
    h=hashlib.sha256()
    for f in paths:
        with f.open('rb') as stream:
            while n:
                b=stream.read(min(n,1048576))
                if not b:break
                h.update(b)
                n-=len(b)
        if not n:return h.hexdigest()
    raise ValueError(f'short audio prefix by {n} bytes')
def arrival_digest(path,cutoff):
    h=hashlib.sha256()
    with path.open('rb') as stream:
        for line in stream:
            h.update(line)
            if int(line.split()[0])>=1000*cutoff:return stream.tell(),h.hexdigest()
    raise ValueError(f'capture did not reach {cutoff}')
def cases():
    for row in (here/'sites.txt').read_text().splitlines():
        tag,site,path,*unused=row.split()
        yield tag,site,path
    for tag in ['pre-fw','pre-observed-fw','late31-fw']:
        yield tag,'FW','texas/AO73FW-1.s16'

out=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
out.writerow(['name','capture','receipt_cutoff_exclusive','audio_bytes','audio_sha256','map_bytes_including_cutoff_row','map_sha256','orbit_sha256'])
for tag,site,path in cases():
    log=dict(s.split('=',1) for s in (data/(tag+'-drift-fit.txt')).read_text().splitlines()[:6])
    n=int(log['analyzed_prefix_bytes'])
    cutoff=int(log['receipt_cutoff_exclusive'])
    f=audio/path
    sources=[f] if f.is_file() else sorted(f.parent.glob(f.name+'.[0-9][0-9]'))
    orbit=geometry/(site+'39444.orbit.tsv')
    out.writerow([tag,path,cutoff,n,digest(sources,n),*arrival_digest(f.with_suffix('.tsv'),cutoff),hashlib.sha256(orbit.read_bytes()).hexdigest()])
