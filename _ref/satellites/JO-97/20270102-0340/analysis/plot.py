"""Render the JO-97 study's native measurements. No audio is read."""
import math
import runpy
import sys
from datetime import datetime, timezone
from pathlib import Path
from xml.sax.saxutils import escape

lib=runpy.run_path("_ref/satellites/RS-44/20270102-0150/analysis/plot.py")
tracked="--tracked" in sys.argv
if tracked:
    sys.argv.remove("--tracked")
out,geometry=map(Path,sys.argv[1:3])
start=float(sys.argv[3])
end=start+245.76
names={"FW":"Fort Worth","Ntx":"North Texas","FL":"Florida","IN":"Indiana",
       "WV":"West Virginia","VA":"Virginia","NM2":"New Mexico","AR":"Arkansas","LV":"Colorado"}
palette=["#54e4b7","#ffad61","#77bafa","#f08fb1","#e7dc71","#c6a8ff","#ed8888","#b6dca1"]
series={}
for site in sys.argv[4:]:
    rows=lib["read_trace"](out/(site+("-1s-tracked20.csv" if tracked else "-1s-frozen20.csv")))
    series[site]=[r for r in rows if start<=r["utc"]<=end]
if not series or any(not values for values in series.values()):
    raise ValueError("aligned tone powers required")
angles=lib["read_elevation"](geometry,set(series)|{"CP"})
colors=dict(zip(series,palette,strict=False))
colors["CP"]="#f4f6fc"
names["CP"]="Cedar Park TX"
left,right=102,1442
x=lambda t:left+(t-start)/245.76*(right-left)
y=lambda db:592-(db+25)/55*384
el=lambda deg:820-deg/60*138
stamp=lambda t:datetime.fromtimestamp(t,timezone.utc).strftime("%H:%M:%S")
exact=lambda t:datetime.fromtimestamp(t,timezone.utc).strftime("%H:%M:%S.%f")[:-3]
svg=['<svg xmlns="http://www.w3.org/2000/svg" width="1500" height="934" viewBox="0 0 1500 934" role="img" aria-labelledby="title desc">',
     '<title id="title">JO-97 recorded downlink tone strength</title>',
     '<desc id="desc">Independent tone fits by receiver. One-second estimates, centered 15-second averages, and predicted elevations for the same time interval.</desc>',
     '<rect width="1500" height="934" fill="#101923"/>']
def text(x,y,s,size=14,color="#b6c8d5",align="start",weight=400):
    svg.append(f'<text x="{x:.1f}" y="{y:.1f}" font-family="DejaVu Sans, sans-serif" font-size="{size}" font-weight="{weight}" text-anchor="{align}" fill="{color}">{escape(str(s))}</text>')
def line(x1,y1,x2,y2,color="#364c5b",width=1,dash="none"):
    svg.append(f'<path d="M{x1:.1f} {y1:.1f}L{x2:.1f} {y2:.1f}" stroke="{color}" stroke-width="{width}" stroke-dasharray="{dash}" fill="none"/>')
def path(pairs,axis,color,width,opacity=1,dash="none"):
    points=[]
    last=None
    for t,v in pairs:
        if v is None:
            last=None
            continue
        move="M" if last is None or t-last>1.5 else "L"
        points.append(f"{move}{x(t):.2f} {axis(v):.2f}")
        last=t
    if points:
        svg.append(f'<path d="{" ".join(points)}" stroke="{color}" opacity="{opacity}" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round" stroke-dasharray="{dash}" fill="none"/>')
text(left,52,"JO-97   /   Tracked tones · exploratory" if tracked else "JO-97   /   Matrix FSK tones · frozen fit",30,"#f6faff",weight=650)
text(left,85,f"2 January 2027   ·   {exact(start)}–{exact(end)} UTC   ·   245.76 s DATA word   ·   145.859 MHz USB web receivers",17)
for i,site in enumerate(colors):
    pos=left+i*(right-left)/len(colors)
    line(pos,123,pos+25,123,colors[site],3,"4 4" if site=="CP" else "none")
    text(pos+33,128,names.get(site,site),14,"#f6faff")
text(left,177,"Excess SNR in 20 Hz",18,"#f6faff",weight=600)
text(right,177,"Fine lines show 1 s estimates. Bold lines pool 15 s of linear power.",15,align="end")
for low,high in [(208,592),(682,820)]:
    svg.append(f'<rect x="{left}" y="{low}" width="{right-left}" height="{high-low}" fill="#162633"/>')
    for t in range(math.ceil(start/30)*30,math.floor(end/30)*30+1,30):
        line(x(t),low,x(t),high)
        if low==682:
            text(x(t),850,stamp(t),14,align="middle")
for v in range(-25,31,5):
    line(left,y(v),right,y(v),"#658398" if v==0 else "#2c414f")
    text(left-13,y(v)+5,f"{v} dB",13,align="end")
for v in range(0,61,15):
    line(left,el(v),right,el(v),"#2c414f")
    text(left-13,el(v)+5,f"{v}°",13,align="end")
for t in ([] if tracked else [start+92.25]):
    line(x(t),208,x(t),592,"#b4c5d2",1.4,"5 5")
    text(x(t)+9,200,"Held-out windows begin",12)
def draw_signal(site,rows,dash="none"):
    raw=[(r["utc"],10*math.log10(r["excess"]/r["noise"]) if r["excess"]>0 else None) for r in rows]
    clip=lambda pairs:((t,v if v is not None and -25<=v<=30 else None) for t,v in pairs)
    path(clip(raw),y,colors[site],1.15,.35)
    path(clip(lib["rolling_power"](rows)),y,colors[site],3.25,1,dash)
for site,rows in series.items():
    draw_signal(site,rows)
restart=out/"NM2-restart-fixed-1s-frozen20.csv"
if not tracked and restart.exists() and "NM2" in series:
    resumed=lib["read_trace"](restart)
    draw_signal("NM2",[r for r in resumed if start<=r["utc"]<=end],"8 5")
    text(right,200,"Dashed orange shows New Mexico after reconnect",12,colors["NM2"],"end")
text(left,652,"Predicted elevation",18,"#f6faff",weight=600)
text(right,652,"Each receiver uses its own downlink prediction. The dotted line shows the uplink station.",15,align="end")
for site in colors:
    data=sorted((t,v) for t,v in angles[site].items() if start<=t<=end)
    if not data:
        raise ValueError("site geometry missing")
    path(data,el,colors[site],2.5,1,"3 5" if site=="CP" else "none")
text(left,885,"Opposite-parity frequency tracks use accepted one-minute blocks throughout the recording. These estimates include refitting." if tracked else "Only independently aligned sites appear. Fits use the first 90 s. Overlapping windows and local noise make the traces correlated.",14)
text(left,910,"Gaps indicate missing, nonpositive or off-scale estimates. Site gains are uncalibrated. The vertical axis measures relative signal strength.",14)
svg.append("</svg>")
(out/("snr-tracked.svg" if tracked else "snr.svg")).write_text("\n".join(svg)+"\n")
