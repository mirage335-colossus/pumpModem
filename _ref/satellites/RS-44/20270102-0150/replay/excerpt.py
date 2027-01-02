"""Select a reproducible prefix by packet receipt time, never by decoded content."""
import argparse
from pathlib import Path
from shutil import copyfile
from hashlib import sha256

p=argparse.ArgumentParser()
p.add_argument('audio',type=Path)
p.add_argument('orbit',type=Path)
p.add_argument('output',type=Path)
p.add_argument('through',type=int,help='Unix second strictly after the final included packet')
args=p.parse_args()
table=args.audio.with_suffix('.tsv')
rows=[]
last=0
for line in table.open('rb'):
    ms,cursor,dial=map(int,line.split())
    if ms>=args.through*1000:
        break
    if cursor<=last or dial!=435622000:
        raise ValueError('invalid packet map')
    last=cursor
    rows.append(line)
else:
    raise ValueError('recording did not reach requested cutoff')
if len(rows)<100:
    raise ValueError('too few packets')
with args.audio.open('rb') as audio:
    data=audio.read(last)
if len(data)!=last:
    raise ValueError('missing audio')
args.output.mkdir(parents=True,exist_ok=False)
# The original Jan 1 fixture builder uses fixed input names.
(args.output/'LV-RS44-1.adpcm').write_bytes(data)
(args.output/'LV-RS44-1.tsv').write_bytes(b''.join(rows))
copyfile(args.orbit,args.output/'LV.orbit')
print('input',args.audio.name,'through_exclusive',args.through,'packets',len(rows),'bytes',last,
      'sha256',sha256(data).hexdigest())
