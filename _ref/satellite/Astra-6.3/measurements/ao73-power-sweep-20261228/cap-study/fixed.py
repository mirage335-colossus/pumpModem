"""Render the fixed vs. scheduled power comparison from the archived tables."""
import csv
from datetime import datetime, timezone
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as dates
import matplotlib.pyplot as plt

root = Path(__file__).resolve().parent
with (root / "ao73.csv").open() as f:
    series = [{k: float(v) for k, v in r.items()} for r in csv.DictReader(f)]
with (root / "../comparison/comparison.csv").open() as f:
    data = [r for r in csv.DictReader(f) if r["site"] == "NM" and r["session"] == "evening"
            and r["signal"] == "DATA" and r["snr_db"]]
anchor, = [float(r["snr_db"]) for r in data if float(r["nominal_w"]) == 8.75]
measured = [(datetime.fromisoformat(r["sample_utc"]), float(r["snr_db"]) - anchor)
            for r in data if float(r["nominal_w"]) == 35]
time = [datetime.fromtimestamp(r["unix_utc"], timezone.utc) for r in series]
direct = [r["change_combined_db"] for r in series]
fixed = [r["constant_35_db"] for r in series]
settings = [r["nominal_w"] for r in series]

ink, muted, blue, ochre, pale = "#132e46", "#425d73", "#145d9b", "#b4470e", "#fbe7cb"
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11, "text.color": ink,
                     "axes.spines.top": False, "axes.spines.right": False,
                     "axes.spines.left": False, "axes.edgecolor": "#d9e2ed",
                     "axes.labelcolor": ink, "axes.axisbelow": True, "axes.labelpad": 9,
                     "xtick.color": muted, "ytick.color": muted,
                     "xtick.major.size": 0, "ytick.major.size": 0})
fig = plt.figure(figsize=(12.4, 7.2))
fig.text(.073, .925, "AO-73   /   Where fixed 35 W helps", fontsize=22, weight="bold")
fig.text(.073, .875, "Cedar Park to Alamogordo    •    28 Dec 2026 UTC    •    Both sites above 5°    •    Upright verticals",
         fontsize=12, color=muted)
link = fig.add_axes([.094, .365, .856, .427])
power = fig.add_axes([.094, .151, .856, .122], sharex=link)
for ax in (link, power):
    ax.grid(axis="y", linewidth=.85, color="#e1e8ef")
    ax.tick_params(pad=8)
    ax.set_xlim(time[0], time[-1])
    ax.xaxis.set_major_locator(dates.MinuteLocator(interval=1, tz=timezone.utc))
    ax.xaxis.set_major_formatter(dates.DateFormatter("%H:%M", tz=timezone.utc))
link.set(ylim=(-11.6, 12), yticks=[-10, -5, 0, 5, 10], ylabel="Relative link level (dB)")
link.tick_params(labelbottom=False)
link.axhline(0, color=muted, lw=1, ls=(0, (5, 5)))
link.fill_between(time, direct, fixed, color=pale)
link.plot(time, fixed, color=blue, lw=2.6, label="Fixed 35 W model")
link.plot(time, direct, color=ochre, lw=2.3, ls=(0, (4, 2)), label="Stepped PEP model")
link.scatter(*zip(*measured), color=ink, s=61, marker="D", edgecolor="white", lw=1.2, zorder=5,
             label="Recorded 35 W DATA")
link.legend(loc="lower center", bbox_to_anchor=(.5, 1.002), frameon=False, ncol=3, fontsize=11.1)
def label(i, y, message, offset, align="center"):
    link.annotate(message, xy=(time[i], y), xytext=offset, textcoords="offset points",
                  color=ink, ha=align, va="center", size=10.5, weight="bold",
                  arrowprops=dict(arrowstyle="->", color=muted, lw=1),
                  bbox=dict(fc="white", alpha=.88, ec="none", pad=1.5))
label(46, (fixed[46]+direct[46])/2, "Receiver low on ascent\n35 W adds 2.44 dB", (4, 116))
label(212, direct[212], "Near the zenith null at 84.2°\nBoth −8.13 dB", (120, 19))
label(506, direct[506], "At the 5° cutoff\nBoth −9.59 dB", (-93, 3))
label(402, (fixed[402]+direct[402])/2, "35 W adds 2.44 dB", (22, 76))
power.set(ylabel="PEP (W)", yticks=[20, 25, 35], ylim=(17.7, 38))
power.fill_between(time, settings, 35, color=pale, step="mid")
power.axhline(35, color=blue, lw=2.5)
power.step(time, settings, where="mid", lw=2.2, color=ochre, ls=(0, (4, 2)))
fig.text(.073, .05, "Zero is the 8.75 W success. Curves show modeled C/N₀ changes. Diamonds show measured 100 Hz SNR changes.",
         fontsize=10.7, color=muted)
fig.text(.073, .019, "The recorded bursts were separate transmissions. The decoder threshold is unknown.",
         fontsize=10.7, color=muted)
fig.savefig(root / "fixed.png", dpi=145, metadata={"Software": "Matplotlib"})
