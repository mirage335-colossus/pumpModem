"""Check each packet timeline without reading or changing audio."""
import csv,pathlib as p,datetime as dt,sys
def fmt(t):return dt.datetime.fromtimestamp(t,dt.timezone.utc).isoformat(timespec='milliseconds').replace('+00:00','Z')
def count(n):return (n//1009*1001+max(n%1009-8,0))*2
def q(x,a):return sorted(x)[int(len(x)*a)]
fout=sys.argv[1]
cand=sorted(p.Path().glob('*-RS44*.adpcm'))
with open(fout,'w') as f:
 w=csv.writer(f);w.writerow(['source','estimated_start_UTC','estimated_end_exclusive_UTC','duration_s','bytes','packets','dial_Hz','early_origin_p99_minus_p01_ms','max_packet_interval_ms','packet_delays_over_800ms','DATA_overlap_s','DATA_first_to_last_arrival_s','last_packet_UTC'])
 for name in cand:
  if not name.stat().st_size:continue
  x=[(int(t)/1000,int(b),int(d)) for t,b,d in csv.reader(open(name.with_suffix('.tsv')),delimiter='\t')]
  assert all(d==435622000 for _,_,d in x)
  assert all(a[1]<b[1] for a,b in zip(x,x[1:]))
  if 'results' in fout:assert name.stat().st_size==x[-1][1]
  gaps=[(b[0]-a[0])*1000 for a,b in zip(x,x[1:])]
  times=[t-count(b)/48000 for t,b,d in x if x[0][0]+4<t<x[0][0]+50]
  if len(times)<30:times=[t-count(b)/48000 for t,b,d in x]
  clock=q(times,.01);lo=clock-.170;duration=count(x[-1][1])/48000;hi=lo+duration
  overlap=max(min(hi,1798767599.616)-max(lo,1798767108.096),0)
  late=sum(t-count(b)/48000-clock>.800 for t,b,d in x)
  arrival=max(0,min(x[-1][0],1798767599.616)-max(x[0][0],1798767108.096))
  w.writerow([name,fmt(lo),fmt(hi),round(duration,3),x[-1][1],len(x),435622000,round((q(times,.99)-clock)*1000,1),round(max(gaps or [0]),2),late,round(overlap,3),round(arrival,3),fmt(x[-1][0])])
