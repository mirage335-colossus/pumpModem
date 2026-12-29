"""Plot the native shared-budget series from standard input."""
import csv
import sys
from pathlib import Path
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D

root = Path(__file__).resolve().parent
data = list(csv.DictReader(sys.stdin))
ink, muted, fixed, step, light = "#142d46", "#465d75", "#ac4620", "#086c68", "#f8e5cf"
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11, "text.color": ink,
                     "axes.spines.top": False, "axes.spines.right": False,
                     "axes.spines.left": False, "axes.edgecolor": "#d9e2ed",
                     "axes.labelcolor": ink, "axes.axisbelow": True, "axes.labelpad": 9,
                     "xtick.color": muted, "ytick.color": muted, "xtick.major.size": 0, "ytick.major.size": 0})
fig = plt.figure(figsize=(12.4, 7.0))
fig.text(.075, .93, "How much could another caller lose?", size=22, weight="bold")
fig.text(.075, .874, "Modeled shared gain reduction   •   20° antenna lobe   •   Other signals request 90% of available output",
         size=12, color=muted)
fig.legend([Line2D([], [], color=fixed, lw=2.5), Line2D([], [], color=step, lw=2.5),
            Line2D([], [], color=muted, lw=1.1, ls="--")],
           ["Fixed 35 W", "Stepped PEP", "1 and 3 dB comparison levels"], loc="upper left",
           bbox_to_anchor=(.067, .848), ncol=3, frameon=False)
for i, (geo, slope, heading, detail) in enumerate([
        ("evening", "idle20", "High pass over Cedar Park", "Archived geometry   •   1% idle noise case"),
        ("high1350", "idle12", "Long pass peaking at 20°", "1,350 km orbit   •   6.3% idle noise case")]):
    x = .08 + .47*i
    ax = fig.add_axes([x, .276, .403, .365])
    fig.text(x, .718, heading, size=14, weight="bold")
    fig.text(x, .672, detail, size=11, color=muted)
    lines = []
    for flag in ("1", "0"):
        lines.append([float(r["loss_db"]) for r in data if r["geometry"] == geo and
                      r["slope"] == slope and r["fixed"] == flag])
    minutes = [j/60 for j in range(len(lines[0]))]
    ax.set(xlim=(0, minutes[-1]), ylim=(0,4.45), yticks=[0,1,2,3,4],
           xticks=range(0, int(minutes[-1])+1, 2), xlabel="Minutes from start of window")
    if not i:
        ax.set_ylabel("Other caller’s carrier loss (dB)")
    ax.tick_params(pad=7)
    ax.grid(axis="y", color="#e4e9f0")
    for y in [1,3]:
        ax.axhline(y,color=muted,ls="--",lw=1)
    ax.fill_between(minutes, lines[0], lines[1], color=light)
    for curve, color in zip(lines, [fixed,step]):
        ax.plot(minutes, curve, color=color, lw=2.3)
    counts = [sum(v>=3 for v in line) for line in lines]
    fig.text(x, .145, f"At least 3 dB of loss for {counts[0]} s vs {counts[1]} s", weight="bold", size=12)
fig.text(.075,.074,"These are sensitivity tests with uninterrupted DATA and different relay gains. The nominal model gives zero loss here.",
         color=muted, size=10.6)
fig.text(.075,.037,"Actual loading and voice intelligibility were not measured. The dashed lines are illustrative.", color=muted, size=10.6)
fig.savefig(root / "sharing.png", dpi=145, metadata={"Software": "Matplotlib"})
