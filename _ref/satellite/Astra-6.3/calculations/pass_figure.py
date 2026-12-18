"""Plot calculated frequencies for the selected RS-44 window. Writes SVG to stdout."""
from historical_geometry import Arc, RS2, site, rate

orbit = Arc("2020-04-30T17:00:00", RS2)
a, b = site(40, -90), site(40, -78)
t0 = 23*3600+29*60+33
times = range(t0, t0+836, 5)
through = lambda t: orbit.path(a,b,t)
self_echo = lambda t: orbit.path(a,a,t)
print('''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 960 615" width="960" height="615" role="img" aria-labelledby="title desc">
<title id="title">An inverting pass from two stations</title>
<desc id="desc">At the beginning the through shift is nearly +6 kHz and at the end nearly −6 kHz. The largest rate occurs in the middle. The sender's own return differs from the remote path.</desc>
<rect width="960" height="615" fill="#fbfcfb"/>
<g font-family="DejaVu Sans, sans-serif" fill="#163044">''')
def label(x,y,s,size=15,anchor="start",bold=False,color="#163044"):
    weight = 700 if bold else 400
    print(f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" fill="{color}" font-weight="{weight}">{s}</text>')

def line(x,y,u,v,color,width=1,dash="none"):
    print(f'<line x1="{x}" y1="{y}" x2="{u}" y2="{v}" stroke="{color}" stroke-width="{width}" stroke-dasharray="{dash}"/>')

def pos(t):
    return 100+(t-t0)*820/835

def panel(y,h,lo,hi,grid,series):
    height = lambda val: y+h*(hi-val)/(hi-lo)
    for val in grid:
        yy = height(val)
        line(100,yy,920,yy,"#8598aa" if val==0 else "#d5e0e3")
        label(85,yy+5,str(val),14,"end")
    for tick in range(0,14,2):
        xx = pos(t0+60*tick)
        line(xx,y,xx,y+h,"#d5e0e3")
    for fun,color,dash in series:
        xy = " ".join(f"{pos(t):.1f},{height(fun(t)):.1f}" for t in times)
        print(f'<polyline points="{xy}" stroke="{color}" stroke-width="3" fill="none" stroke-dasharray="{dash}"/>')

green,blue,red = "#007365","#275897","#b34220"
label(36,40,"The largest tuning rate comes near the middle of the pass",24,bold=True)
label(36,69,"RS-44   /   1 May 2020   /   40° N, 90° W to 40° N, 78° W   /   calculated with SGP4",16)
for x,txt,col,dash in ((100,"Remote path A to B",green,"none"),(380,"Self-return A to A",blue,"8 5"),(669,"Downlink at B alone",red,"2 5")):
    line(x,100,x+34,100,col,3,dash)
    label(x+42,105,txt,15,bold=True,color=col)
label(35,138,"kHz",15,bold=True)
panel(145,200,-10,10,[-10,-5,0,5,10],[(lambda t:through(t)/1000,green,"none"),(lambda t:self_echo(t)/1000,blue,"8 5"),(lambda t:orbit.d(b,t)/1000,red,"2 5")])
label(35,381,"Hz/s",15,bold=True)
panel(391,135,-50,0,[-50,-40,-30,-20,-10,0],[(lambda t:rate(through,t),green,"none"),(lambda t:rate(self_echo,t),blue,"8 5"),(lambda t:rate(lambda x:orbit.d(b,x),t),red,"2 5")])
for tick in range(0,14,2):
    label(pos(t0+60*tick),550,str(tick),15,"middle")
label(510,580,"Minutes since 16:29:33 UTC",16,"middle",True)
label(510,603,"Nominal carriers, no precompensation. These curves are predictions without measured radio or channel effects.",13,"middle")
print("</g></svg>")
