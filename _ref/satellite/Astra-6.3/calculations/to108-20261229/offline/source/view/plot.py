#!/usr/bin/env python3
"""Render measured C++ FFT rows and predicted TO-108 timings as a standalone SVG."""
import binascii, math, struct, sys, zlib
from pathlib import Path

if len(sys.argv) != 7:
    raise SystemExit("usage: plot.py spectrum.tsv ORBIT.tsv FW|NM|NTX START_UNIX END_UNIX output.svg")
data_path, orbit_path, site, start_arg, end_arg, output = sys.argv[1:]
if site not in {"FW", "NM", "NTX"}: raise SystemExit("site must be FW, NM, or NTX")
t0, t1 = float(start_arg), float(end_arg)
if t1 <= t0 or t1-t0 > 1000: raise SystemExit("bad time range")
y0, y1 = 145914000.0, 145936000.0
W, H = 1680, 900
# Parse the C++ measured spectrum. Values are spectral prominence in dB over
# that window's median audio floor, not calibrated power or relay attribution.
cells = {}
with open(data_path) as f:
    header = next(f, "")
    if header.strip() != "utc\trf_sat_frame_hz\trel_db": raise SystemExit("bad spectrum header")
    for line in f:
        try: t, rf, db = map(float, line.split())
        except ValueError: continue
        if t0 <= t <= t1 and y0 <= rf <= y1:
            x = min(W-1, max(0, int((t-t0)/(t1-t0)*W)))
            y = min(H-1, max(0, int((y1-rf)/(y1-y0)*H)))
            # A sample spans one 0.125-second hop and one 8-Hz bin. Paint
            # its nearest pixel footprint so continuous spectrum remains legible
            # when a long pass is fitted to a screen-sized figure.
            dx=max(1,math.ceil(W*.125/(t1-t0)))
            dy=max(1,math.ceil(H*8/(y1-y0)))
            for xx in range(x,min(W,x+dx)):
                for yy in range(max(0,y-dy//2),min(H,y+dy//2+1)):
                    cells[xx,yy]=max(cells.get((xx,yy),-30),db)
# Dark navy noise floor through a restrained blue/cyan/yellow prominence scale.
def rgb(db):
    a=max(0.0,min(1.0,(db-3.0)/26.0))
    stops=[(0.0,(8,13,35)),(.28,(28,53,105)),(.58,(34,143,171)),(.82,(223,189,72)),(1.,(255,246,194))]
    for i in range(1,len(stops)):
        if a <= stops[i][0]:
            u=(a-stops[i-1][0])/(stops[i][0]-stops[i-1][0]); p,q=stops[i-1][1],stops[i][1]
            return tuple(round(p[j]*(1-u)+q[j]*u) for j in range(3))
    return (255,246,194)
raw=bytearray()
for y in range(H):
    raw.append(0)
    for x in range(W): raw.extend(rgb(cells.get((x,y),-30)))
def chunk(typ, dat): return struct.pack(">I",len(dat))+typ+dat+struct.pack(">I",binascii.crc32(typ+dat)&0xffffffff)
png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",W,H,8,2,0,0,0))+chunk(b"IDAT",zlib.compress(bytes(raw),6))+chunk(b"IEND",b"")
import base64
# SVG coordinates have an 80px left, 45px top plot margin, and a 50px right margin.
L,T,R,B=100,70,70,95
CW,CH=W,H
svgw,svgh=L+CW+R,T+CH+B
sx=lambda t:L+(t-t0)/(t1-t0)*CW
sy=lambda f:T+(y1-f)/(y1-y0)*CH
parts=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{svgw}" height="{svgh}" viewBox="0 0 {svgw} {svgh}">', '<rect width="100%" height="100%" fill="#fff"/>', '<style>text{font-family:Arial,sans-serif;fill:#182333}.small{font-size:16px}.axis{font-size:16px}.title{font-size:25px;font-weight:bold}</style>', f'<text x="{L}" y="36" class="title">TO-108 receive window · {site} · satellite-frame frequency</text>', f'<image x="{L}" y="{T}" width="{CW}" height="{CH}" href="data:image/png;base64,{base64.b64encode(png).decode()}"/>']
# Horizontal RF ticks and UTC ticks.
for f in range(145914000,145936001,2000):
    y=sy(f);parts += [f'<path d="M{L} {y:.1f}H{L+CW}" stroke="#a8b3c0" stroke-opacity=".35"/>',f'<text x="{L-10}" y="{y+5:.1f}" text-anchor="end" class="axis">{f/1e6:.3f}</text>']
for i in range(9):
    x=L+i*CW/8;t=t0+i*(t1-t0)/8
    hh=math.floor(t/3600)%24; mm=math.floor(t/60)%60; ss=round(t)%60
    parts += [f'<path d="M{x:.1f} {T}V{T+CH}" stroke="#a8b3c0" stroke-opacity=".27"/>',f'<text x="{x:.1f}" y="{T+CH+26}" text-anchor="middle" class="axis">{hh:02}:{mm:02}:{ss:02}Z</text>']
# Nominal schedule guide. It shows what an ideal line would look like in this
# satellite-frame plot, not a claim that a relay responded.
def region(a,b,color,opacity):
    aa=max(t0,a);bb=min(t1,b)
    if bb>aa: parts.append(f'<rect x="{sx(aa):.1f}" y="{T}" width="{sx(bb)-sx(aa):.1f}" height="{CH}" fill="{color}" fill-opacity="{opacity}"/>')
def hline(freq,label,color,dash="7 5",width=2):
    y=sy(freq); parts.append(f'<path d="M{L} {y:.1f}H{L+CW}" stroke="{color}" stroke-width="{width}" stroke-dasharray="{dash}"/>')
    parts.append(f'<text x="{L+CW-7}" y="{y-5:.1f}" text-anchor="end" class="small" fill="{color}">{label}</text>')
# DATA interval and its predicted RF occupied bandwidth are hypotheses from
# the scheduled 435.280-MHz placement; the schedule itself is outside this tool.
D0,D1=1798517373.44,1798517429.76
region(D0,D1,"#ed325d",.10)
# Satellite-frame limits of generated tone values across all 32 positions.
parts.append(f'<rect x="{sx(D0):.1f}" y="{sy(145926000):.1f}" width="{sx(D1)-sx(D0):.1f}" height="{sy(145924000)-sy(145926000):.1f}" fill="#ed325d" fill-opacity=".18" stroke="#d62352" stroke-width="2"/>')
hline(145925000,"DATA nominal center 145.925 MHz","#d62352","8 5",2)
# The single executed long marker pair.
markers=[(1798517306.44,145930000,"LOW")]
for a,f,n in markers:
    region(a,a+14.2633,"#47c78a",.11)
    # fixed tone, 0.28 s gap, then +375 Hz up on uplink => -375 Hz down
    for begin,end,rf in ((a,a+4.65,f),(a+4.93,a+10.28,f-375)):
        if end<=t0 or begin>=t1: continue
        y=sy(rf);parts.append(f'<path d="M{sx(max(t0,begin)):.1f} {y:.1f}H{sx(min(t1,end)):.1f}" stroke="#12875a" stroke-width="3"/>')
    if t0<=a+7<t1: parts.append(f'<text x="{sx(a+7):.1f}" y="{T+22}" class="small" fill="#087b51">{n}</text>')
# Earlier fixed terrestrial line location, transformed into this pass's satellite
# frame using that site's current predicted range rate. Label is explicitly historical.
orbit=[]
with open(orbit_path) as f:
    next(f,None)
    for line in f:
        row=line.split()
        if len(row)>=5:
            try: orbit.append((float(row[0]),float(row[4])))
            except ValueError: pass
if orbit:
    points=[]
    for k in range(401):
        t=t0+(t1-t0)*k/400; j=next((i for i in range(len(orbit)-1) if orbit[i][0]<=t<=orbit[i+1][0]),None)
        if j is None:continue
        a,b=orbit[j],orbit[j+1];rr=a[1]+(b[1]-a[1])*(t-a[0])/(b[0]-a[0]);q=1-rr/299792.458
        points.append((sx(t),sy(145931452/q)))
    if len(points)>1:
        d='M'+' L'.join(f'{x:.1f} {y:.1f}' for x,y in points)
        parts += [f'<path d="{d}" fill="none" stroke="#ee762b" stroke-width="3" stroke-dasharray="10 6"/>', ]
parts += [f'<text x="{L+8}" y="{T+CH+45}" class="small" fill="#bd4d12">Orange dash = prior 145.931452 MHz received line location projected by orbit (source unresolved)</text>', f'<rect x="{L}" y="{T}" width="{CW}" height="{CH}" fill="none" stroke="#283747"/>', f'<text x="24" y="{T+CH/2}" transform="rotate(-90 24 {T+CH/2})" text-anchor="middle" class="axis">Frequency in satellite frame (MHz)</text>', f'<text x="{L+CW/2}" y="{T+CH+62}" text-anchor="middle" class="axis">UTC · 0.25-second Hann spectra, 0.125 s step, 4 Hz FFT bins (every other bin shown)</text>', f'<text x="{L}" y="{svgh-12}" class="small">Color shows spectral prominence above the local median. The green and red overlays predict the marker and Matrix return.</text>', '</svg>']
Path(output).write_text('\n'.join(parts))
print(f"wrote {output}; measured cells={len(cells)}; limits={t0:.3f}..{t1:.3f} UTC")
