"""Plot measured per-tone powers. No audio processing."""
import csv, math, sys
from pathlib import Path
out=Path(sys.argv[1])
with (out/"AR-tones.tsv").open() as f:
    rows=[r for r in csv.DictReader(f,delimiter="\t") if r["width_Hz"]=="62.5"]
assert [int(r['segment']) for r in rows]==list(range(128))
svg=['<svg xmlns="http://www.w3.org/2000/svg" width="1300" height="630" viewBox="0 0 1300 630">',
     '<title>SO-131 received Matrix FSK at NG5P in Arkansas</title>',
     '<rect width="1300" height="630" fill="#101923"/>']
def label(x,y,s,size=15,color="#b7c7d8",anchor="start"):
    svg.append(f'<text x="{x}" y="{y}" font-family="DejaVu Sans, sans-serif" font-size="{size}" fill="{color}" text-anchor="{anchor}">{s}</text>')
def line(x1,y1,x2,y2,c="#32465b",w=1):
    svg.append(f'<path d="M{x1:.1f} {y1:.1f}L{x2:.1f} {y2:.1f}" stroke="{c}" stroke-width="{w}" fill="none"/>')
x=lambda i:92+i*9
y=lambda db:506-(db+25)*6.5
label(92,46,"SO-131   /   Tone strength at NG5P, Arkansas",28,"#f6faff")
label(92,81,"2 January 2027   ·   04:09:08.352 UTC opening   ·   128 scheduled positions   ·   62.5 Hz measurement band",17)
label(92,115,"SNR (dB)",15,"#f6faff")
label(x(96)+8,115,"Final 32 positions · fixed offset",14,"#ffb376")
svg.append('<rect x="956" y="130" width="288" height="381" fill="#1e2f3a"/>')
for db in range(-25,31,5):
    line(x(0),y(db),x(128),y(db),"#63798c" if db==0 else "#32465b")
    label(77,y(db)+5,db,14,anchor="end")
for n in range(0,129,16):
    line(x(n),130,x(n),511,"#ffb376" if n==96 else "#32465b")
    label(x(n),536,f"{n*.16:g}",14,anchor="middle")
for i,r in enumerate(rows):
    snr=float(r["excess_SNR_dB"])
    if math.isfinite(snr):
        svg.append(f'<circle cx="{x(i+.5)}" cy="{y(snr):.2f}" r="3.4" fill="#67decb"/>')
        if i and math.isfinite(old):line(x(i-.5),y(old),x(i+.5),y(snr),"#51a99f",1.25)
    else:line(x(i+.5),506,x(i+.5),511,"#95a7b4",2)
    old=snr
for i in range(0,128,8):
    rows8=rows[i:i+8]
    ratio=sum(float(r['signal_plus_noise']) for r in rows8)/sum(float(r['mean_noise']) for r in rows8)-1
    if ratio>0:
        yy=y(10*math.log10(ratio));line(x(i)+2,yy,x(i+8)-2,yy,"#ffb376",4)
label(92,575,"Seconds from DATA opening",16,"#f6faff")
label(1238,575,"Teal points show individual tones. Orange bars pool eight tones in linear power.",15,anchor="end")
label(92,606,"Historical timing diagnostic. Gray ticks mark nonpositive excess. Each receiver score and completion decision comes from a separate replay.",14)
svg.append('</svg>')
(out/"snr.svg").write_text("\n".join(svg)+"\n")
