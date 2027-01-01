"""Aggregate native tone measurements and plot them. Does not read audio."""
import csv, math, sys, os, datetime as dt, statistics as st, pathlib as pl, html, collections
from math import log10
files=sys.argv[1:3]
assert len(files)==2 and all(pl.Path(f).is_file() for f in files)
out=pl.Path(sys.argv[3])
assert 'pumpModem' not in str(out.resolve())
out.mkdir(exist_ok=True,parents=True)
p='results' if len(sys.argv)>4 and sys.argv[4]=='final' else '/tmp'
D=1798767108
END=1798767600
T=range(D,END)
G={int(r['epoch']):r for r in csv.DictReader(open('results/geometry.csv'))}
def clock(t):
 return dt.datetime.fromtimestamp(t-21600,dt.timezone.utc).strftime('%H:%M:%S')
def sumup(rows):
 if not rows:return (None,None,None)
 c,b,n=[sum(float(r[k])*int(r['valid_windows']) for r in rows) for k in ('signal_plus_noise','noise_20hz')]+[sum(int(r['valid_windows']) for r in rows)]
 return (10*log10(c/b-1) if c>b else None,10*log10(c/b),n)
def fmt(x):
 return '' if x==None else round(x,4)
series=[]
for id,f in zip(['LV','NY'],files):
 a={math.floor(float(r['utc'])):r for r in csv.DictReader(open(f)) if int(r['valid_windows'])>0}
 for r in a.values():
  if 'noise_20hz' not in r: assert r['noise_bandwidth_hz']=='20'; r['noise_20hz']=r['noise_reference']
 assert all(v['alignment_consistent']=='1' for v in a.values())
 line={}
 for t in T:
  sect=[a[u] for u in range(t-2,t+3) if u in a]
  if t not in a:continue
  r=a[t]
  one,ratio,n=sumup([r])
  five,r5,n5=sumup(sect) if len(sect)==5 else (None,None,0)
  line[t]=(one,ratio,five,r5,n,r['residual_hz'],r['signed_excess'],r['noise_20hz'])
 series.append(line)
 print(id,'SNR and contrast, dB; integrated over valid frames',sumup([a[t] for t in T if t in a]))
 for name,test in [('before max',lambda t:t<1798767282),('50 W interval',lambda t:1798767282<=t<1798767437),('after max',lambda t:t>=1798767437),('within 30s of peak',lambda t:1798767328<=t<1798767388)]:
  print(name,sumup([a[t] for t in T if t in a and test(t)]))
with open(p+'/tone-trace.csv','w') as csvf:
 w=csv.writer(csvf)
 w.writerow(['UTC_second_begin','CST_second_begin','DATA_elapsed_s_approx','CP_azimuth_deg','CP_elevation_deg','CP_range_km','modeled_Auto_PEP_W']+[id+'_'+col for id in ('LV','NY') for col in ('snr20_dB','contrast20_dB','snr20_dB_5s','contrast20_dB_5s','valid_windows','residual_Hz','signed_excess_power','noise_power')])
 for t in T:
  r=G[t]
  w.writerow(['2027-01-01T'+r['UTC']+'Z','2026-12-31T'+clock(t)+'-06:00',t-D]+[r[k] for k in ('CP_azimuth_deg','CP_elevation_deg','CP_range_km','Auto_PEP_W')]+[v for s in series for v in (([fmt(q) for q in s[t][:4]]+list(s[t][4:])) if t in s else ['']*8)])
svg=[];add=svg.append
W,H=1650,1470
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}"><rect width="100%" height="100%" fill="#ffffff"/>')
ink='#142e40'; quiet='#485e70'; grid='#dce4e9'; peak='#9f4203'; co='#026b82'; ny='#7044aa'; power='#a25413'
def text(x,y,val,size=19,col=ink,weight=400,anchor='start'):
 add(f'<text x="{x:.1f}" y="{y:.1f}" font-family="Noto Sans, sans-serif" font-size="{size}" font-weight="{weight}" fill="{col}" text-anchor="{anchor}">{html.escape(str(val))}</text>')
def path(pts,color,width=1.5,opa=1,dash=''):
 a=[]; first=True
 for pt in pts:
  if pt is None:first=True;continue
  a.append(('M' if first else 'L')+'%.2f %.2f'%pt);first=False
 if a:add(f'<path d="{" ".join(a)}" fill="none" stroke="{color}" stroke-width="{width}" stroke-linejoin="round" stroke-opacity="{opa}" '+(f'stroke-dasharray="{dash}"' if dash else '')+'/>')
def rec(x,y,w,h,c,op=1):
 add(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" fill="{c}" opacity="{op}"/>')
left,right=135,1590
x=lambda t:left+(t-D)/(END-D)*(right-left)
P=1798767358
def axis(top,height,lo,hi,ticks,unit='',shaded=True):
 y=lambda v:top+height*(hi-v)/(hi-lo)
 if shaded:rec(x(1798767282),top,x(1798767437)-x(1798767282),height,'#fdf5e9')
 for t in range(1798767120,END+1,60):path([(x(t),top),(x(t),top+height)],grid,1)
 for k in ticks:
  path([(left,y(k)),(right,y(k))],grid if k else '#96a7af',1.4 if k else 1.8)
  text(left-16,y(k)+6,str(k).replace('-','−')+unit,17,quiet,400,'end')
 path([(x(P),top),(x(P),top+height)],peak,1.6,.85,'5 5')
 return y
text(54,61,'RS-44    /    Matrix FSK downlink',39,ink,650)
text(55,100,'31 Dec 2026   ·   Cedar Park, Texas   ·   19:31:48–19:39:59 CST   ·   192 tones   ·   2.56 s per tone',22,quiet)
text(1590,58,'435.636 MHz nominal',23,ink,600,'end')
text(1590,98,'01 Jan 2027 UTC',18,quiet,400,'end')
text(left,154,'Expected-tone SNR in 20 Hz',23,ink,650)
path([(640,148),(691,148)],co,1.8,.55);text(701,154,'1 second',18)
path([(851,148),(902,148)],co,4);text(912,154,'5 seconds',18)
rec(1070,140,4,15,'#85919a');text(1088,154,'No positive excess',18)
rec(1332,136,32,20,'#fdf1de');text(1375,154,'50 W model',18)
def snr_panel(y0,name,color,s):
 text(left,y0-16,name,22,color,650)
 if s is series[0]:
  path([(x(1798767223),y0-6),(x(1798767301),y0-6)],'#ac6728',2.5)
  text((x(1798767223)+x(1798767301))/2,y0-16,'Other carrier in band',16,peak,500,'middle')
 ymin,ymax=-20,25
 y=axis(y0,222,ymin,ymax,[-20,-10,0,10,20])
 for t in T:
  if t not in s:continue
  v=s[t][0]
  if v==None:rec(x(t+.5)-.9,y0+227,1.8,9,'#74818b')
  else:add(f'<circle cx="{x(t+.5):.2f}" cy="{y(max(ymin,min(ymax,v))):.2f}" r="1.6" fill="{color}" fill-opacity=".62"/>')
 for i,wd,op in [(0,1.4,.46),(2,3.3,1)]:
  path([(x(t+.5),y(max(ymin,min(ymax,s[t][i])))) if t in s and s[t][i]!=None else None for t in T],color,wd,op)
 text(39,y0+22,'dB',18,quiet,500)
snr_panel(220,'Loveland, Colorado',co,series[0])
snr_panel(518,'Highland, New York',ny,series[1])
text(left,816,'Cedar Park elevation',21,ink,650)
text(x(P),816,'76.5°   ·   19:35:58',19,peak,600,'middle')
text(right,816,'Modeled Auto power shown below',18,quiet,400,'end')
y=axis(835,100,30,80,[30,50,70],'°')
path([(x(t+.5),y(float(G[t]['CP_elevation_deg']))) for t in T],ink,3.2)
y=axis(959,72,30,53,[35,50],' W')
path([(x(t+.5),y(float(G[t]['Auto_PEP_W']))) for t in T],power,3.2)
for t in range(1798767120,END+1,60):text(x(t),1068,clock(t)[:5],18,ink,500,'middle')
text(47,1068,'CST',18,quiet)
# A separate full-pass time scale shows actual receiver coverage beyond DATA.
path([(55,1100),(1592,1100)],grid,1.4)
text(55,1145,'Recording coverage during the full Cedar Park pass',22,ink,650)
text(1590,1145,'Bars show recorded audio, including unconfirmed sites',18,quiet,400,'end')
lo,hi=1798766721,1798768047
X=lambda t: 270+(right-270)*(t-lo)/(hi-lo)
rec(X(D),1190,X(END)-X(D),123,'#dae9ef')
text((X(D)+X(END))/2,1182,'DATA   ·   491.52 s',17,ink,600,'middle')
for t in [lo,hi]:text(X(t),1182,clock(t),17,quiet,500,'start' if t==lo else 'end')
coverage='results/coverage.csv' if p=='results' else '/tmp/rs44-coverage.csv'
segs=list(csv.DictReader(open(coverage)))
for i,(key,label,c) in enumerate([('LV','Colorado',co),('NY','New York',ny),('WV','West Virginia','#758897'),('NM','New Mexico','#758897')]):
 cy=1208+i*30
 text(55,cy+4,label,17,ink,500)
 rec(X(lo),cy-8,X(hi)-X(lo),11,'#ecf0f2',.7)
 for seg in segs:
  if not seg['source'].startswith(key):continue
  a=max(lo,dt.datetime.fromisoformat(seg['estimated_start_UTC'].replace('Z','+00:00')).timestamp())
  b=min(hi,dt.datetime.fromisoformat(seg['estimated_end_exclusive_UTC'].replace('Z','+00:00')).timestamp())
  if b>a:rec(X(a),cy-8,X(b)-X(a),11,c)
for t in (D,END):path([(X(t),1190),(X(t),1313)],'#577783',1.4,.85,'4 4')
path([(55,1333),(1592,1333)],grid,1.4)
text(55,1372,'Each trace compares predicted tones with nearby noise. The thick line pools five seconds of linear power before conversion to dB.',18)
text(55,1405,'Gray ticks indicate no positive excess. A second carrier near 435.62939 MHz affected some Colorado measurements. Values clip at −20 and +25 dB.',18)
text(55,1438,'Receiver gain, interference and propagation affect these levels. The power curve is modeled. These recordings cannot establish absolute downlink watts.',18,quiet)
add('</svg>')
(out/'rs44-snr.svg').write_text('\n'.join(svg))
