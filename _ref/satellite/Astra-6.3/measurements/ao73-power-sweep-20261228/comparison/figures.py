"""Plots from archived measurements. See compare.py."""
from datetime import datetime
import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

INK, BLUE, TEAL = "#132841", "#24519a", "#00796d"
RUST, GREY, GRID, SKY = "#b34716", "#52667e", "#e1e8ef", "#d9e7fd"
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11,
                     "text.color": INK, "axes.labelcolor": INK, "axes.spines.top": False,
                     "axes.spines.right": False, "axes.spines.left": False, "axes.edgecolor": GRID,
                     "xtick.color": GREY, "ytick.color": GREY, "xtick.major.size": 0,
                     "ytick.major.size": 0, "axes.axisbelow": True})


def date(s):
    return datetime.fromisoformat(s.rstrip("Z"))


def values(rows, k):
    return [r[k] for r in rows]


def db(x):
    return f"{x:.1f}".replace("-", "−")


def new(title, subtitle, height=8.6):
    f = plt.figure(figsize=(12.6, height), facecolor="white")
    f.text(.075, .948, title, fontsize=21, fontweight="bold")
    f.text(.076, .903, subtitle, color=GREY, fontsize=12)
    return f


def axis(f, bounds, label):
    a = f.add_axes(bounds)
    a.grid(axis="y", color=GRID, lw=.85)
    a.set_ylabel(label, labelpad=10)
    a.tick_params(pad=7)
    return a


def legend(a, cols, y=1.03):
    a.legend(loc="lower left", ncol=cols, bbox_to_anchor=(0, y), borderaxespad=0,
             frameon=False, fontsize=10.5, columnspacing=1.6, handlelength=2.3, handletextpad=.55)


def tag(a, x, y, text, color, offset=(0, 10), ha="center", size=10.5):
    a.annotate(text, (x, y), xytext=offset, textcoords="offset points", fontsize=size,
               va="center", color=color, ha=ha, fontweight="bold",
               bbox=dict(fc="white", ec="none", pad=.45, alpha=.94))


def save(f, root, name):
    f.savefig(root / name, dpi=155, metadata={"Software": "Matplotlib"})
    plt.close(f)


def measured(data, cw, root):
    f = new("AO-73   /   Measured and predicted Matrix SNR",
            "Cedar Park, TX  →  AO-73  →  Alamogordo, NM     •     28 Dec 2026 UTC     •     Fixed USB audio drive     •     100 Hz bandwidth", 9.0)
    a = axis(f, [.095, .48, .87, .33], "Matrix DATA SNR  (dB)")
    b = axis(f, [.095, .186, .87, .195], "Measured − ideal  (dB)")
    start = date(data[0]["opening_utc"])
    x = [(date(r["opening_utc"]) - start).total_seconds() for r in data]
    for ax in (a, b):
        ax.set_xlim(-14, x[-1]+14)
        ax.set_xticks(x, labels=[])
        ax.grid(axis="x", color=GRID, lw=.75, ls=":")
    a.set_ylim(-6, 19)
    a.set_yticks([-5, 0, 5, 10, 15])
    a.fill_between(x, values(data, "tilt_min_snr_db"), values(data, "tilt_max_snr_db"),
                   color=SKY, label="5° TX tilt, all headings")
    a.plot(x, values(data, "ranges_only_snr_db"), "--", lw=1.7, color=GREY, label="Power + slant ranges")
    a.plot(x, values(data, "ideal_snr_db"), "-D", ms=6, mfc="white", mew=1.8, lw=2.2, color=BLUE,
           label="Power + ranges + ideal verticals")
    a.scatter(x, values(data, "snr_db"), s=96, c=TEAL, label="Measured DATA", edgecolor="white", lw=1.4, zorder=6)
    for i, (t, r) in enumerate(zip(x, data)):
        y, target = r["snr_db"], r["ideal_snr_db"]
        if y is None:
            tag(a, t, target, "No verified return", GREY, (0, 31))
        else:
            a.vlines(t, y, target, color=TEAL, lw=1.4, ls=":", zorder=4)
            tag(a, t, y, db(y), TEAL, [(-3, 15), (-12, -11), (10, -12), (0, 0), (0, -15)][i])
        if i:
            tag(a, t, target, db(target), BLUE, (0, 14))
    legend(a, 4)
    b.set_ylim(-13.4, 1.9)
    b.set_yticks([-12, -9, -6, -3, 0])
    b.axhline(0, lw=1.1, color=GREY)
    for rows, offset, col, marker, label in [(data, -3, TEAL, "o", "Matrix DATA"), (cw, 3, RUST, "s", "Morse ID")]:
        xx = [t+offset for t in x]
        b.scatter(xx, values(rows, "residual_db"), color=col, marker=marker, s=65, ec="white", zorder=5, label=label)
        for i, (t, r) in enumerate(zip(xx, rows)):
            y = r["residual_db"]
            if y is not None and i:
                b.vlines(t, y, 0, color=col, lw=1.2, alpha=.64)
                tag(b, t, y, db(y), col, (offset*2, -13), "right" if offset < 0 else "left")
    tag(b, x[0], 0, "Reference", GREY, (0, -19), size=10)
    tag(b, x[3], -5.4, "No SNR estimate", GREY, (0, 0), size=10)
    legend(b, 2, 1.015)
    for j, (header, labels) in enumerate([
        ("Nominal TX", [f'{r["nominal_w"]:g} W' for r in data]),
        ("Start UTC", [r["opening_utc"][11:19] for r in data]),
        ("TX / RX elev.", [f'{r["tx_el_deg"]:.1f}° / {r["rx_el_deg"]:.1f}°' for r in data]),
        ("TX / RX km", [f'{r["tx_range_km"]:.0f} / {r["rx_range_km"]:.0f}' for r in data])]):
        y = .155 - j*.0245
        f.text(.085, y, header, ha="right", color=GREY, fontsize=9.5)
        for t, v in zip(x, labels):
            f.text(.095+.87*(t+14)/(x[-1]+28), y, v, ha="center", color=INK, fontsize=10,
                   fontweight="bold" if j == 0 else "normal")
    f.text(.075, .027, "Each signal uses its first 35 W return as reference. Lines join predicted values at bursts only. Geometry shown at DATA midpoint.",
           fontsize=10.2, color=GREY)
    save(f, root, "measured-vs-ideal.png")


def full_pass(series, all_data, root):
    f = new("AO-73   /   Full-pass prediction at a constant 35 W",
            "Cedar Park to Alamogordo     •     28 Dec 2026 UTC     •     Both sites above their geometric horizons     •     1 s orbit samples")
    a = axis(f, [.095, .575, .865, .235], "Elevation  (°)")
    b = axis(f, [.095, .152, .865, .32], "Matrix SNR in 100 Hz  (dB)")
    times = [date(r["utc"]) for r in series]
    peak = times[values(series, "tx_el_deg").index(max(values(series, "tx_el_deg")))]
    for ax in (a, b):
        ax.set_xlim(times[0], times[-1])
        ax.xaxis.set_major_locator(mdates.MinuteLocator(interval=1))
        ax.xaxis.set_major_formatter(mdates.DateFormatter("%H:%M"))
        ax.grid(axis="x", color=GRID, ls=":")
        ax.axvline(peak, color=GREY, ls=":", lw=1.25, zorder=0)
    a.set_ylim(0, 96)
    a.set_yticks([0, 20, 40, 60, 80])
    a.tick_params(labelbottom=False)
    a.axhspan(0, 10, color="#f4e9d9")
    a.plot(times, values(series, "tx_el_deg"), color=BLUE, label="Cedar Park TX", lw=2.2)
    a.plot(times, values(series, "rx_el_deg"), color=RUST, label="Alamogordo RX", lw=2.2)
    for i, r in enumerate(all_data):
        t, y = date(r["sample_utc"]), r["tx_el_deg"]
        good = r["snr_db"] is not None
        a.scatter(t, y, color=TEAL if good else INK, marker="o" if good else "x", s=56, zorder=5,
                  label=("Verified return" if i == 2 else "Unverified burst" if i == 0 else None))
        tag(a, t, y, f'{r["nominal_w"]:g} W', TEAL if good else INK,
            [(0, 13), (-14, 14), (22, 13), (25, 12), (16, 16), (0, 18), (13, 15)][i], size=9.5)
    tag(a, peak, 84, "84.2° peak", BLUE, (-18, 1), "right")
    tag(a, times[65], 5, "10° tree-line estimate", GREY, (0, 0), size=9.5)
    legend(a, 4)
    b.set_ylim(-19, 21)
    b.set_yticks([-15, -10, -5, 0, 5, 10, 15, 20])
    b.fill_between(times, values(series, "tilt_min_snr_db"), values(series, "tilt_max_snr_db"),
                   color=SKY, label="5° TX tilt, all headings")
    b.plot(times, values(series, "ranges_only_snr_db"), "--", lw=1.7, color=GREY, label="Slant ranges only")
    b.plot(times, values(series, "ideal_snr_db"), color=BLUE, lw=2.2, label="Ranges + ideal verticals")
    ok = [r for r in all_data if r["snr_db"] is not None]
    b.scatter([date(r["sample_utc"]) for r in ok], [r["snr_db"] - r["power_delta_db"] for r in ok],
              s=90, color=TEAL, ec="white", lw=1.2, label="DATA scaled to 35 W", zorder=5)
    tag(b, peak, -14, "Tilt can move the null", BLUE, (-14, 0), "right", size=10)
    legend(b, 4)
    f.text(.075, .048, "All predictions use the first 35 W DATA return as reference. Scaling each measured point assumes a linear response to nominal power.",
           color=GREY, fontsize=10.2)
    f.text(.075, .022, "Shading shows model sensitivity to an unknown tilt direction. No transmission sampled the zenith null.", color=GREY, fontsize=10.2)
    save(f, root, "full-pass.png")


def response(rows, root):
    f = new("AO-73   /   Does the relay response flatten at high power?",
            "Changes in dB from each path’s first 35 W burst     •     28 Dec 2026 UTC     •     Dashed lines show a 1 dB rise per 1 dB of input", 7.9)
    a = axis(f, [.095, .218, .376, .56], "SNR change after both path corrections  (dB)")
    b = axis(f, [.584, .218, .376, .56], "SNR change after RX path correction  (dB)")
    for ax in (a, b):
        ax.grid(axis="x", color=GRID, ls=":")
        ax.set_ylim(-17.4, 4)
        ax.set_yticks([-16, -12, -8, -4, 0, 4])
        ax.set_xlim((-7.5, 1.5) if ax is a else (-7.5, 3.5))
        ax.plot(ax.get_xlim(), ax.get_xlim(), "--", color=GREY, lw=1.5)
        ax.set_xticks([-6, -3, 0] if ax is a else [-6, -4, -2, 0, 2])
        ax.axhline(0, color=GRID, zorder=0)
    for sig, color, marker, label in [("DATA", TEAL, "o", "Matrix DATA"), ("CW", RUST, "s", "Morse ID")]:
        nm = [r for r in rows if r["signal"] == sig and r["site"] == "NM" and r["residual_db"] is not None]
        ny = [r for r in rows if r["signal"] == sig and r["site"] == "NY" and r["residual_db"] is not None]
        a.scatter(values(nm[1:], "power_delta_db"), [r["residual_db"]+r["power_delta_db"] for r in nm[1:]],
                  s=135 if sig == "DATA" else 60, c=color, marker=marker, label=label, ec="white", zorder=5)
        for group, filled in [(nm, True), (ny, False)]:
            b.scatter(values(group[1:], "uplink_proxy_db"), values(group[1:], "observed_minus_downlink_delta_db"),
                      s=82, facecolors=color if filled else "white", edgecolors=color, lw=1.7, marker=marker, zorder=5)
    for ax in (a, b):
        ax.scatter(0, 0, color=INK, marker="D", s=60, zorder=6)
    a.plot([], [], "D", color=INK, label="35 W reference")
    legend(a, 3, 1.025)
    b.text(0, 1.065, "Solid = Alamogordo    /    Open = Highland, NY", transform=b.transAxes, fontsize=10.6)
    a.set_xlabel("Nominal TX power relative to 35 W  (dB)", labelpad=9)
    b.set_xlabel("Estimated uplink change at AO-73  (dB)", labelpad=9)
    for x, y, txt in [(-6, -4.2, "8.75 W"), (-3, -6.1, "17.5 W"), (-1.05, -12.5, "Late 35 W")]:
        tag(a, x, y, txt, INK, (0, 0))
    for x, y, txt in [(-5.6, -11.5, "8.75 W"), (-.9, -4.4, "17.5 W"), (-1.9, -14.5, "Late 35 W"),
                      (1.6, 2.8, "NY 35 W")]:
        tag(b, x, y, txt, INK, (0, 0))
    f.text(.075, .068, "Left   •   Alamogordo alone. At the same 35 W setting, the path-corrected returns differ by 9–11 dB.", fontsize=11)
    f.text(.075, .032, "Right   •   Separate 35 W references for each site and signal. These are inferred changes, with no calibrated satellite power readings.",
           color=GREY, fontsize=10.2)
    save(f, root, "power-response.png")


def render(rows, series, root):
    nm = [r for r in rows if r["site"] == "NM" and r["session"] == "evening"]
    data = [r for r in nm if r["signal"] == "DATA"]
    cw = [r for r in nm if r["signal"] == "CW" and r["pcm_db"] == -8]
    measured([r for r in data if r["pcm_db"] == -8], cw, root)
    full_pass(series, data, root)
    response(rows, root)
