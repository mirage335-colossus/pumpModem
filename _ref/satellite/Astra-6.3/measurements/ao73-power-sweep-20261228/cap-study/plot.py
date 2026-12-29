"""Plot precomputed native link-budget deltas, using the archived pass only."""
import csv
from pathlib import Path
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
from matplotlib.patches import Patch

root = Path(__file__).resolve().parent
with (root/"ao73.csv").open() as f:
    records = [{k: float(v) for k, v in r.items()} for r in csv.DictReader(f)]
peak = max(range(len(records)), key=lambda i: records[i]["tx_el_deg"])
ink, muted, blue, green, red = "#142942", "#536780", "#2b57a2", "#007864", "#a54719"
plt.rcParams.update({"font.family":"DejaVu Sans", "font.size":11, "text.color":ink,
                     "axes.spines.top":False, "axes.spines.right":False,
                     "axes.spines.left":False, "axes.edgecolor":"#d9e2ed",
                     "axes.labelcolor":ink, "axes.axisbelow":True, "axes.labelpad":9,
                     "xtick.color":muted,"ytick.color":muted,"xtick.major.size":0,"ytick.major.size":0})
fig=plt.figure(figsize=(12.6,7.3))
fig.text(.07,.927,"AO-73   /   Would the proposed limits buy 3 dB?",fontsize=22,weight="bold")
fig.text(.07,.872,"Full drive at each cap   •   Cedar Park to Alamogordo, 28 Dec 2026   •   Model relative to the successful 8.75 W burst",color=muted,fontsize=12)
wide=fig.add_axes([.083,.222,.49,.515])
zoom=fig.add_axes([.645,.222,.321,.515])
for ax in (wide,zoom):
    ax.tick_params(pad=7)
    ax.grid(axis="y", lw=.85, color="#e1e8ef")
    ax.set_xlabel("Transmitter elevation  (degrees)")
    ax.axhline(0,color=muted,linewidth=.9)
    ax.axhline(3,color=red,linewidth=1.6,ls="--")
    for track,col in [(records[:peak+1],blue),(records[peak:][::-1],green)]:
        el=[r["tx_el_deg"] for r in track]
        ax.fill_between(el,[r["tilt_min_db"] for r in track],[r["tilt_max_db"] for r in track],
                        color=col,alpha=.125,lw=0)
        ax.plot(el,[r["change_combined_db"] for r in track],color=col,lw=2.35)
wide.set(xlim=(4,86),ylim=(-27,9),xticks=[5,10,20,30,40,50,60,70,80],
         yticks=[-25,-20,-15,-10,-5,0,3,6],ylabel="Change in combined C/N₀  (dB)")
wide.axvspan(10,30,fc="#efe4cd",alpha=.44,zorder=-3)
wide.set_title("Both sides of the pass",loc="left",fontsize=13,weight="bold",pad=13)
wide.annotate("5° tilt can bring the antenna null\nclose to the 84.2° pass peak",
              (84.22,-22), xytext=(39,-19.3), color=muted,fontsize=10.5,ha="left",
              arrowprops=dict(arrowstyle="->",color=muted,connectionstyle="arc3,rad=.2"))
zoom.set(xlim=(10,30),ylim=(-10,6),xticks=[10,15,20,25,30],yticks=[-9,-6,-3,0,3,6])
zoom.set_title("Detail at 10°–30°",loc="left",fontsize=13,weight="bold",pad=13)
zoom.axvline(15,color=muted,ls=":",lw=.9)
zoom.text(12.5,4.65,"25 W",ha="center",weight="bold",color=muted)
zoom.text(20.1,4.65,"20 W",ha="center",weight="bold",color=muted)
for track,col,off in [(records[:peak+1],blue,(-2,-25)),(records[peak:],green,(6,-18))]:
    p=min(track,key=lambda r:abs(r["tx_el_deg"]-20))
    x,y=p["tx_el_deg"],p["change_combined_db"]
    zoom.scatter([x],[y],color=col,zorder=5,edgecolor="white",s=72)
    txt=f'{y:+.1f} dB'.replace("-","−")+f'\nRX {p["rx_el_deg"]:.1f}°'
    zoom.annotate(txt,(x,y),textcoords="offset points",xytext=off,ha="left",va="center",color=col,
                  fontsize=10,weight="bold",bbox=dict(fc="white",alpha=.88,ec="none",pad=.2))
lines=[Line2D([],[],color=blue,lw=2.6), Line2D([],[],color=green,lw=2.6),
       Patch(fc="#cfdee8"), Line2D([],[],color=red,lw=1.6,ls="--")]
fig.legend(lines,["Rising","Setting","5° TX tilt, all headings","+3 dB vs. reference"],loc="lower center",
           bbox_to_anchor=(.5,.061),ncol=4,frameon=False,fontsize=11)
fig.text(.07,.022,"The decoding threshold is unknown. The model includes both slant ranges, verticals and low-angle losses.",
         fontsize=10.4,color=muted)
fig.savefig(root/"elevation.png",dpi=155,metadata={"Software":"Matplotlib"})
