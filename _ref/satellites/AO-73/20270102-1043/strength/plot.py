"""Render archived 8-visit statistical summaries, never raw audio."""
from pathlib import Path
from html import escape
import csv,math,sys
d=Path(sys.argv[1])
with (d/'bins.csv').open() as f:
    data=list(csv.DictReader(f))
out=['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1120 840" width="1120" height="840" role="img" aria-labelledby="title detail">',
 '<title id="title">AO-73 downlink strength and frequency during the January 2 pass</title>',
 '<desc id="detail">Cross-validated known-tone signal-to-noise ratios in 48 Hz, frequency offset and Cedar Park elevation. Blanks mean no scored data or no positive excess.</desc>',
 '<rect width="1120" height="840" fill="#ffffff"/>','<g font-family="DejaVu Sans, sans-serif" fill="#172c3b">']
def text(x,y,msg,size=15,w=400,anchor='start'):
    out.append(f'<text x="{x}" y="{y}" font-size="{size}" font-weight="{w}" text-anchor="{anchor}">{escape(msg)}</text>')
def line(x,y,u,v,c='#e2e8ee',width=1):
    out.append(f'<line x1="{x:.2f}" y1="{y:.2f}" x2="{u:.2f}" y2="{v:.2f}" stroke="{c}" stroke-width="{width}" fill="none"/>')
def point(x,y,c):
    out.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="3" fill="{c}"/>')
def x(t):return 96+980*t/286.72
text(45,41,'AO-73   /   Received tone strength',27,700)
text(45,71,'2 Jan 2027  ·  10:51:28.128 UTC opening  ·  8 visits per bin (10.24 s)  ·  opposite-parity frequency tracks',16)
colors={'FW':'#1d61c3','LV':'#007768','MB':'#9d409e','NM':'#c24b00'}
for j,(tag,title) in enumerate(zip(colors,['Fort Worth','Loveland','Blumenort','New Mexico segments'])):
    left=[95,322,535,755][j]
    line(left,105,left+30,105,colors[tag],3);text(left+42,110,title,16,600)
def panel(title,y0,y1,field,ticks):
    text(45,y0-15,title,17,600)
    low,high=ticks[0],ticks[-1]
    def y(v):return y1-(y1-y0)*(v-low)/(high-low)
    for t in range(0,281,40):line(x(t),y0,x(t),y1)
    for v in ticks:
        line(96,y(v),1076,y(v),'#b7c9d3' if v==0 else '#e2e8ee')
        text(83,y(v)+5,str(v),14,400,'end')
    for tag in sorted(set(r['site'] for r in data)):
        key=tag[:2]
        if key not in colors or (field=='tx_el_deg' and tag!='FW'):continue
        color=colors[key] if field!='tx_el_deg' else '#30434d'
        prev=None
        for r in data:
            if r['site']!=tag:continue
            if not r[field] or (field=='median_residual_hz' and (not r['median_delta_hz'] or float(r['median_delta_hz'])>16)):
                prev=None
                continue
            v=float(r[field])
            if v<low or v>high:
                prev=None
                continue
            here=(x(float(r['mid_s'])),y(v))
            if prev:line(*prev,*here,color,2.2)
            point(*here,color)
            prev=here
panel('Signal-to-noise ratio in 48 Hz  (dB)',157,383,'snr48_db',[-30,-20,-10,0,10,20,30])
panel('Residual after receiver-site Doppler correction  (Hz)',439,588,'median_residual_hz',[1500,2000,2500,3000,3500,4000,4500])
panel('Spacecraft elevation at Cedar Park  (degrees)',642,731,'tx_el_deg',[0,30,60,90])
for t in range(0,281,40):text(x(t),755,str(t),14,400,'middle')
text(587,779,'Seconds after DATA opening',15,500,'middle')
text(45,807,'Gaps indicate absent data or nonpositive pooled excess. Residuals require tracks to agree within 16 Hz by median.',14)
text(45,828,'The 2.56 s tracks are a secondary diagnostic. Values include local filtering, interference and gain changes.',14)
out.append('</g></svg>')
(d/'downlink.svg').write_text('\n'.join(out)+'\n')
