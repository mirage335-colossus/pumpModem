"""Render the ISS diagnostic from tabulated per-window native powers only."""
from pathlib import Path
from datetime import datetime, timezone
import csv,sys,math
from xml.sax.saxutils import escape
root=Path(sys.argv[1])
start=float((root/'tones.tsv').read_text().split(' start=')[1].split()[0])
with (root/'time-course.tsv').open() as f: data=list(csv.DictReader(f,delimiter='\t'))
names={"Ntx":"North Texas","OR":"Oregon 1","OR2":"Oregon 2","WV":"West Virginia","AR":"Arkansas","NY":"New York","FL":"Florida"}
sites=list(dict.fromkeys(r['site'] for r in data))
if not sites:raise ValueError("no DATA windows")
h=258+len(sites)*266
svg=[f'<svg xmlns="http://www.w3.org/2000/svg" width="1320" height="{h}" viewBox="0 0 1320 {h}">',
     '<title>ISS FM upper-sideband evidence by receiver</title>',
     f'<rect width="1320" height="{h}" fill="#101923"/>']
def text(x,y,caption,size=15,color="#c1d2df",align="start"):
    svg.append(f'<text x="{x}" y="{y}" font-family="DejaVu Sans, sans-serif" font-size="{size}" text-anchor="{align}" fill="{color}">{escape(str(caption))}</text>')
def line(x,y,a,b,color="#31465d",w=1,dash="none"):
    svg.append(f'<path d="M{x:.1f} {y:.1f} L{a:.1f} {b:.1f}" stroke="{color}" stroke-width="{w}" stroke-dasharray="{dash}" fill="none"/>')
x=lambda index:104+index*1.8
text(104,49,"ISS FM   /   Scheduled tone contrast",28,"#f4f8fb")
stamp=datetime.fromtimestamp(start,timezone.utc).strftime('%H:%M:%S.%f')[:-3]
text(104,82,f"2 January 2027   ·   {stamp} UTC opening   ·   640 positions over 20.48 seconds   ·   112.5 Hz aperture",17)
line(104,118,147,118,"#62e0bd",3)
text(157,124,"Scheduled positions",16)
line(395,118,438,118,"#f9b078",2.5,"6 4")
text(449,124,"Other positions, 500 Hz away",16)
text(x(640),124,"Contrast = 10 log₁₀[(signal + noise) / background]",15,align="end")
for p,site in enumerate(sites):
    passed=next(r['primary_pass'] for r in data if r['site']==site)=='1'
    method='series' if passed else 'historical'
    rows=[r for r in data if r['site']==site and r['fit']==method]
    top=188+266*p
    state="Primary alignment passed" if passed else "Primary alignment failed · historical timing only"
    text(104,top-16,names.get(site,site),19,"#f6f8ff")
    text(x(640),top-16,state,15,"#79e4ca" if passed else "#f9b078","end")
    high=max(10,5*math.ceil(max(float(r[field]) for r in rows for field in ['contrast_dB','wrong_contrast_dB'])/5))
    low=min(-5,5*math.floor(min(float(r[field]) for r in rows for field in ['contrast_dB','wrong_contrast_dB'])/5))
    y=lambda value:top+188*(high-value)/(high-low)
    edge=(15.708 if passed else 15.36)/.032
    svg.append(f'<rect x="{x(edge):.2f}" y="{top}" width="{x(640)-x(edge):.2f}" height="188" fill="#1f3140"/>')
    for v in range(low,high+1,5):
        line(x(0),y(v),x(640),y(v),"#668496" if v==0 else "#304253")
        text(92,y(v)+5,f"{v} dB",13,align="end")
    for i in range(0,641,80):
        line(x(i),top,x(i),top+188)
        text(x(i),top+211,f"{.032*i:g}",13,align="middle")
    for field,color,w,dash in [('wrong_contrast_dB','#f9b078',1.8,"5 3"),('contrast_dB','#62e0bd',2.7,'none')]:
        last=None
        for row in rows:
            index=int(row['window'])+5
            value=float(row[field])
            if last and index-last[0]==10:line(x(last[0]),y(last[1]),x(index),y(value),color,w,dash)
            last=index,value
text(104,h-55,"Seconds from opening. Each point pools ten 32 ms tones in linear power. Shading marks the approximate held-out interval.",15)
text(104,h-26,"Known-pattern diagnostic only. A rejected fit does not establish reception or a signal level. These ratios do not measure RF watts.",15)
svg.append('</svg>')
(root/'contrast.svg').write_text('\n'.join(svg)+'\n')
