"""Check regenerated data against the original measured tables on the reference build."""
from pathlib import Path
import sys
archive=Path(__file__).resolve().parent
other=Path(sys.argv[1])
n=m=0
failures=[]
for src in sorted(archive.rglob('*')):
    if src.suffix not in ('.csv','.tsv','.svg','.txt') or src.name=='sites.txt':
        continue
    dst=other/src.relative_to(archive)
    a,b=src.read_bytes(),dst.read_bytes()
    if src.name.endswith('-fit.txt'):
        assert a.startswith(b'input=') and b.startswith(b'input=')
        a,b=a.split(b'\n',1)[1],b.split(b'\n',1)[1]
        m+=1
    else:
        n+=1
    if a!=b:failures.append(src.relative_to(archive).as_posix())
print(f'Compared {n} complete files and {m} fit logs after the capture pathname.')
if failures:sys.exit('Differences: '+', '.join(failures))
