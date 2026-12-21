#!/usr/bin/env python3
"""Regenerate the bundled civil-time tables from local, pinned inputs.

Development-only requirements are Python 3.13 and Shapely 2.1.2.
No downloads are performed. The compiled application does not use Python.
Usage is described in ../station-time.md.
"""
import argparse,datetime,hashlib,json,pathlib,sys,time,zipfile,zoneinfo
from zoneinfo._common import load_data
import shapely
from shapely.geometry import shape,box
from shapely import STRtree
parser=argparse.ArgumentParser()
parser.add_argument("boundary_zip",type=pathlib.Path)
parser.add_argument("output",type=pathlib.Path)
parser.add_argument("--zoneinfo",type=pathlib.Path,default=pathlib.Path("/usr/share/zoneinfo"))
args=parser.parse_args()
assert (args.zoneinfo/"tzdata.zi").read_text().splitlines()[0]=="# version 2026f"
zoneinfo.reset_tzpath([str(args.zoneinfo)])
assert hashlib.sha256(args.boundary_zip.read_bytes()).hexdigest()=="2d160501c844d382233f30b0cd0db2533fe17f93a118a3d38959fe73e3ac20c3"
start=time.monotonic()
with zipfile.ZipFile(args.boundary_zip) as z:data=json.loads(z.read("combined.json"))
zones=[f["properties"]["tzid"] for f in data["features"]]
assert len(zones)<512
polys=[];ids=[]
for i,f in enumerate(data['features'],1):
 g=shape(f['geometry'])
 for poly in (g.geoms if g.geom_type=='MultiPolygon' else [g]):
  polys.append(poly);ids.append(i)
shapely.prepare(polys)
tree=STRtree(polys);nodes=[];unique={};stats=[0]*9

def visit(l,b,r,t,depth):
 stats[depth]+=1
 cell=box(l,b,r,t)
 hit=[i for i in tree.query(cell) if polys[i].intersects(cell)]
 if not len(hit):return 0
 values={ids[i] for i in hit}
 if len(values)==1 and any(polys[i].covers(cell) for i in hit):return values.pop()
 if depth==8:return 0
 x=(l+r)/2;y=(b+t)/2
 children=(visit(l,b,x,y,depth+1),visit(x,b,r,y,depth+1),visit(l,y,x,t,depth+1),visit(x,y,r,t,depth+1))
 if children[0]<512 and len(set(children))==1:return children[0]
 if children not in unique:
  unique[children]=len(nodes)//4+512;nodes.extend(children)
 return unique[children]
roots=[]
for lat in range(-90,90,2):
 for lon in range(-180,180,2):roots.append(visit(lon,lat,lon+2,lat+2,0))
 print(lat,len(nodes),int(time.monotonic()-start),file=sys.stderr,flush=True)

names=zones
lo=0;hi=4133980800 # 2101-01-01
abbr=[];result=[]
def typ(z,t):
 d=datetime.datetime.fromtimestamp(t,datetime.timezone.utc).astimezone(z)
 a=d.tzname();o=int(d.utcoffset().total_seconds())
 if a not in abbr:abbr.append(a)
 return o,abbr.index(a)
for name in names:
 z=zoneinfo.ZoneInfo(name)
 with open(str(args.zoneinfo/name),'rb') as f: raw=load_data(f)
 explicit=[t for t in raw[1] if lo<t<hi]
 times=[lo]+explicit
 last=typ(z,times[-1]);t=times[-1]
 while t<hi:
  n=min(t+86400,hi)
  v=typ(z,n)
  if v!=last:
   a=t;b=n
   while a+1<b:
    m=(a+b)//2
    if typ(z,m)==last:a=m
    else:b=m
   if b<hi:times.append(b)
  t=n;last=v
 out=[]
 for t in times:
  o,a=typ(z,t)
  if not out or out[-1][1:]!=[o,a]:out.append([t,o,a])
 result.append(out)

with args.output.open("w") as out:
    out.write("// Generated from timezone-boundary-builder 2026f / OpenStreetMap (ODbL 1.0)\n")
    out.write("// and IANA tzdata 2026f (public domain). Regeneration and licenses are\n")
    out.write("// under _ref/satellite/Astra-6.3/station-time.md. Do not hand-edit.\n")
    out.write("// Boundary ZIP SHA256 "+hashlib.sha256(args.boundary_zip.read_bytes()).hexdigest()+"\n")
    for key,values in (("roots",roots),("branches",nodes)):
        out.write("static constexpr std::uint32_t "+key+"[]{\n")
        for i in range(0,len(values),24):out.write(",".join(map(str,values[i:i+24]))+",\n")
        out.write("};\n")
    out.write("static constexpr const char* abbreviations[]{"+",".join(json.dumps(x) for x in abbr)+"};\n")
    out.write("static constexpr Offset offsets[]{\n")
    for transitions in result:
        for t,o,a in transitions:out.write("{%d,%d,%d},\n"%(t,o,a))
    out.write("};\nstatic constexpr Zone zones[]{\n")
    index=0
    for name,transitions in zip(names,result):
        out.write("{%s,%d,%d},\n"%(json.dumps(name),index,index+len(transitions)))
        index+=len(transitions)
    out.write("};\n")
print("roots",len(roots),"branches",len(nodes),"transitions",index,file=sys.stderr)
