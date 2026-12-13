#!/usr/bin/env python3
"""Analyse a run of rtc_tsc_logger.py: pairwise offset, its rate of change, and temperature.

Measurement analysis. The quantity is the fractional frequency of the RTC
crystal relative to the system (time-stamp counter) crystal,

    y = (RTC rate - system rate) / nominal rate,

obtained as minus the slope of (system time of the k-th RTC second boundary - k).
The two crystals are independent and neither is a reference, so y and its
changes are pairwise quantities.

Method
  * Keep only boundaries found by tight polling (the read before the detecting
    read started less than MAX_GAP_US earlier).
  * Split the series wherever the boundary phase jumps by more than STEP_US
    between consecutive seconds (the kernel rewriting the RTC) or where data
    are missing for more than MAX_HOLE_S.
  * Inside each segment, tile non-overlapping windows of each length in
    WINDOWS_S and fit a straight line by least squares. The slope gives y for
    that window; the scatter about the line gives the one-sigma uncertainty of
    the slope (white timing error assumed).
  * Rate of change = difference of y between consecutive windows of the same
    length, divided by the spacing of their centres. Its uncertainty follows
    from the two slope uncertainties.
  * Temperatures are averaged over each window.

Run:  python3 -I analyze_pair.py results/run-2026-12-12
Writes <run>.windows.csv and <run>.summary.md.
"""
import csv
import math
import sys

MAX_GAP_US = 100.0
STEP_US = 150.0
MAX_HOLE_S = 5
WINDOWS_S = (30, 60, 100, 300)
TEMPERATURE_COLUMNS = ("k10temp:Tctl", "acpitz:temp1", "thinkpad:CPU", "nvme:Composite",
                       "ath11k_hwmon:temp1", "amdgpu:edge")


def load_edges(path):
    points = []
    with open(path) as handle:
        for row in csv.DictReader(handle):
            try:
                second = int(row["rtc_second"])
                start = int(row["detect_read_start_ns"])
                previous = int(row["previous_read_start_ns"])
            except (ValueError, TypeError, KeyError):
                continue          # a partly written last line while the logger runs
            if (start - previous) / 1e3 > MAX_GAP_US:
                continue
            points.append((second, start))
    return points


def load_temps(path):
    rows = []
    try:
        with open(path) as handle:
            for row in csv.DictReader(handle):
                try:
                    rows.append((int(row["raw_ns"]),
                                 {key: float(row[key]) for key in TEMPERATURE_COLUMNS if key in row}))
                except (ValueError, TypeError):
                    continue
    except OSError:
        pass
    return rows


def segments(points):
    """Split at RTC rewrites and holes. Each segment is a list of (k, x) with
    k seconds since the run's first boundary and x = system seconds - k."""
    second0, start0 = points[0]
    series = [(second - second0, (start - start0) / 1e9 - (second - second0)) for second, start in points]
    result, current = [], [series[0]]
    for previous, point in zip(series, series[1:]):
        hole = point[0] - previous[0] > MAX_HOLE_S
        jump = abs((point[1] - previous[1]) / max(1, point[0] - previous[0])) * 1e6 > STEP_US
        if hole or jump:
            result.append(current)
            current = []
        current.append(point)
    result.append(current)
    return result, start0


def fit(points):
    """Least-squares line; returns (slope, slope sigma, rms residual, centre k)."""
    n = len(points)
    mean_k = sum(k for k, _ in points) / n
    mean_x = sum(x for _, x in points) / n
    skk = sum((k - mean_k) ** 2 for k, _ in points)
    slope = sum((k - mean_k) * (x - mean_x) for k, x in points) / skk
    residual = math.sqrt(sum((x - mean_x - slope * (k - mean_k)) ** 2 for k, x in points) / max(1, n - 2))
    return slope, residual / math.sqrt(skk), residual, mean_k


def solve(matrix, vector):
    """Gaussian elimination for the small normal equations below."""
    n = len(vector)
    rows = [list(matrix[i]) + [vector[i]] for i in range(n)]
    for col in range(n):
        pivot = max(range(col, n), key=lambda r: abs(rows[r][col]))
        rows[col], rows[pivot] = rows[pivot], rows[col]
        if abs(rows[col][col]) < 1e-18:
            return None
        for r in range(n):
            if r != col:
                factor = rows[r][col] / rows[col][col]
                rows[r] = [a - factor * b for a, b in zip(rows[r], rows[col])]
    return [rows[i][n] / rows[i][i] for i in range(n)]


def lagged(series, lag):
    """The sensor series through a first-order lag, starting from its first value."""
    filtered, state, previous = [], series[0][1], series[0][0]
    for raw, value in series:
        dt = (raw - previous) / 1e9
        state += (value - state) * (1.0 - math.exp(-dt / lag)) if lag > 0 else (value - state)
        previous = raw
        filtered.append((raw, state))
    return filtered


def sample(filtered, rows, start0):
    """The lagged temperature at each window centre."""
    values, index = [], 0
    for w in rows:
        target = start0 + w["centre_s"] * 1e9
        while index + 1 < len(filtered) and filtered[index + 1][0] <= target:
            index += 1
        values.append(filtered[index][1])
    return values


def least_squares(columns, y):
    """Fit y on the given columns plus a constant; return (coefficients, rms residual)."""
    n = len(y)
    means = [sum(c) / n for c in columns]
    centred = [[v - m for v in c] for c, m in zip(columns, means)]
    basis = [[1.0] * n] + centred
    matrix = [[sum(a * b for a, b in zip(u, v)) for v in basis] for u in basis]
    vector = [sum(a * b for a, b in zip(u, y)) for u in basis]
    coefficients = solve(matrix, vector)
    if not coefficients:
        return None, None
    residual = math.sqrt(sum((yy - sum(c * u[i] for c, u in zip(coefficients, basis))) ** 2
                             for i, yy in enumerate(y)) / n)
    return coefficients, residual


def lag_section(out, rows, temps, start0, sensor="k10temp:Tctl"):
    """Fit y against first-order-lagged copies of one sensor.

    Descriptive only: it asks which lag, or which pair of lags, makes the
    processor sensor explain the pair's offset best, as rough thermal time
    scales for the paths from the processor to whichever crystals are moving.
    Every fit uses the same windows, so the residuals can be compared.
    """
    series = [(raw, values[sensor]) for raw, values in temps
              if sensor in values and not math.isnan(values[sensor])]
    if len(rows) < 24 or len(series) < 30:
        return
    p = out.append
    discard = min(30, len(rows) // 4)                 # windows dropped so the lag filters settle
    longest = discard * 60.0 / 1.5                    # longest lag given at least 1.5 time constants
    y = [w["y_ppm"] for w in rows][discard:]
    p("## Thermal lag between the processor sensor and the offset (60 s windows, descriptive)\n")
    p(f"`y` fitted against `{sensor}` passed through a first-order lag. The lag with the smallest residual is a "
      "rough time scale for heat to reach whichever crystal is moving. It is a description of this run, not a "
      f"property of a part. Every fit uses the same {len(y)} windows (the first {discard} are dropped so the "
      f"lag filters settle), and only lags up to {longest:.0f} s are tried.\n")
    p("| Lag (s) | Linear fit residual (ppm rms) | Linear slope (ppm/°C) | Quadratic fit residual (ppm rms) |")
    p("| ---: | ---: | ---: | ---: |")
    lags = [lag for lag in (0, 15, 30, 45, 60, 90, 120, 180, 240, 300, 450, 600, 900, 1200) if lag <= longest]
    columns, best = {}, None
    for lag in lags:
        columns[lag] = sample(lagged(series, lag), rows, start0)[discard:]
        linear, r1 = least_squares([columns[lag]], y)
        mean = sum(columns[lag]) / len(y)
        quadratic, r2 = least_squares([columns[lag], [(v - mean) ** 2 for v in columns[lag]]], y)
        if not linear or not quadratic:
            continue
        p(f"| {lag} | {r1:.3f} | {linear[1]:+.3f} | {r2:.3f} |")
        if best is None or r1 < best[1]:
            best = (lag, r1, linear[1])
    spread = math.sqrt(sum((v - sum(y) / len(y)) ** 2 for v in y) / len(y))
    if best:
        p("")
        p(f"Smallest single-lag residual at {best[0]} s: {best[1]:.3f} ppm rms, slope {best[2]:+.3f} ppm per °C of "
          f"lagged sensor temperature. For scale, `y` itself has a spread of {spread:.3f} ppm rms over these windows.\n")
    pair = None
    for fast in lags:
        for slow in lags:
            if slow < 3 * max(fast, 15):
                continue
            coefficients, residual = least_squares([columns[fast], columns[slow]], y)
            if coefficients and (pair is None or residual < pair[0]):
                pair = (residual, fast, slow, coefficients[1], coefficients[2])
    if pair:
        p(f"Two lags together (a fast and a slow path, both linear): smallest residual {pair[0]:.3f} ppm rms with "
          f"{pair[1]} s at {pair[3]:+.3f} ppm/°C and {pair[2]} s at {pair[4]:+.3f} ppm/°C. Two paths fit better "
          "than one if two crystals at different distances from the processor are both moving, or if one crystal "
          "is heated along two paths; this run cannot tell those apart.\n")


def quantile(values, q):
    ordered = sorted(values)
    if not ordered:
        return float("nan")
    return ordered[min(len(ordered) - 1, int(q * len(ordered)))]


def main():
    run = sys.argv[1] if len(sys.argv) > 1 else "results/run"
    points = load_edges(run + ".edges.csv")
    temps = load_temps(run + ".temps.csv")
    segs, start0 = segments(points)
    span = points[-1][0] - points[0][0]

    def window_temperature(k_lo, k_hi):
        lo, hi = start0 + k_lo * 1e9, start0 + k_hi * 1e9
        chosen = [values for raw, values in temps if lo <= raw < hi]
        out = {}
        for key in TEMPERATURE_COLUMNS:
            samples = [values[key] for values in chosen if key in values and not math.isnan(values[key])]
            out[key] = sum(samples) / len(samples) if samples else float("nan")
        return out

    windows = {length: [] for length in WINDOWS_S}
    for segment in segs:
        if len(segment) < 10:
            continue
        k_first, k_last = segment[0][0], segment[-1][0]
        for length in WINDOWS_S:
            k = k_first
            while k + length <= k_last + 1:
                inside = [(kk, x) for kk, x in segment if k <= kk < k + length]
                if len(inside) >= 0.8 * length:
                    slope, sigma, residual, centre = fit(inside)
                    windows[length].append({
                        "centre_s": centre, "y_ppm": -slope * 1e6, "sigma_ppm": sigma * 1e6,
                        "rms_us": residual * 1e6, "temps": window_temperature(k, k + length)})
                k += length

    with open(run + ".windows.csv", "w") as handle:
        handle.write("window_s,centre_s,y_ppm,sigma_ppm,rms_us," + ",".join(TEMPERATURE_COLUMNS) + "\n")
        for length in WINDOWS_S:
            for w in windows[length]:
                handle.write(f"{length},{w['centre_s']:.1f},{w['y_ppm']:.4f},{w['sigma_ppm']:.4f},{w['rms_us']:.2f},"
                             + ",".join(f"{w['temps'][key]:.2f}" for key in TEMPERATURE_COLUMNS) + "\n")

    out = []
    p = out.append
    p("# Clock-pair run: results\n")
    p(f"Generated by `analyze_pair.py` from `{run.split('/')[-1]}.edges.csv` and `.temps.csv`. "
      "Measurement on one laptop; read [the method and its limits](../README.md) first.\n")
    p(f"- Boundaries kept: {len(points):,} over {span:,} s ({span / 3600:.2f} h); segments after splitting at RTC rewrites and holes: {len(segs)}.")
    longest = max(len(segment) for segment in segs)
    p(f"- Longest uninterrupted segment: {longest:,} s.")
    if temps:
        for key in TEMPERATURE_COLUMNS:
            samples = [values[key] for _, values in temps if key in values and not math.isnan(values[key])]
            if samples:
                p(f"- `{key}`: {min(samples):.1f} to {max(samples):.1f} °C (mean {sum(samples) / len(samples):.1f}).")
    p("")
    p("## Pairwise offset and its rate of change by window length\n")
    p("`y` is the RTC crystal's fractional frequency relative to the system crystal. The rate is the change of `y` "
      "between consecutive windows divided by the spacing of their centres (only pairs no more than three window "
      "lengths apart). The noise column is the one-sigma rate that timing error alone would produce, from the fitted "
      "slope uncertainties; rates near or below it are not resolved.\n")
    p("| Window (s) | Windows | y min (ppm) | y median (ppm) | y max (ppm) | Median slope sigma (ppm) | Rate pairs | Rate noise, 1σ (ppb/s) | \\|rate\\| median (ppb/s) | 90th pct | 99th pct | Max (ppb/s) | Max in units of its σ |")
    p("| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |")
    events = []
    for length in WINDOWS_S:
        rows = windows[length]
        if len(rows) < 2:
            continue
        ys = [w["y_ppm"] for w in rows]
        sigmas = [w["sigma_ppm"] for w in rows]
        rates = []
        for a, b in zip(rows, rows[1:]):
            gap = b["centre_s"] - a["centre_s"]
            if gap <= 0 or gap > 3 * length:
                continue
            rate = (b["y_ppm"] - a["y_ppm"]) * 1000.0 / gap
            sigma = math.hypot(a["sigma_ppm"], b["sigma_ppm"]) * 1000.0 / gap
            rates.append((abs(rate), rate, sigma, a, b))
        if not rates:
            continue
        magnitudes = [r[0] for r in rates]
        noise = quantile([r[2] for r in rates], 0.5)
        worst = max(rates, key=lambda r: r[0])
        p(f"| {length} | {len(rows)} | {min(ys):+.3f} | {quantile(ys, 0.5):+.3f} | {max(ys):+.3f} | {quantile(sigmas, 0.5):.3f} | "
          f"{len(rates)} | {noise:.2f} | {quantile(magnitudes, 0.5):.2f} | {quantile(magnitudes, 0.9):.2f} | "
          f"{quantile(magnitudes, 0.99):.2f} | {worst[0]:.2f} | {worst[0] / worst[2]:.1f} |")
        for magnitude, rate, sigma, a, b in sorted(rates, key=lambda r: -r[0])[:5]:
            events.append((length, magnitude, rate, sigma, a, b))
    p("")
    p("## Largest changes\n")
    p("| Window (s) | From centre (s) | y before → after (ppm) | Rate (ppb/s) | ± 1σ | Tctl before → after (°C) | acpitz before → after (°C) |")
    p("| ---: | ---: | ---: | ---: | ---: | ---: | ---: |")
    for length, magnitude, rate, sigma, a, b in events:
        p(f"| {length} | {a['centre_s']:.0f} | {a['y_ppm']:+.3f} → {b['y_ppm']:+.3f} | {rate:+.2f} | {sigma:.2f} | "
          f"{a['temps'].get('k10temp:Tctl', float('nan')):.1f} → {b['temps'].get('k10temp:Tctl', float('nan')):.1f} | "
          f"{a['temps'].get('acpitz:temp1', float('nan')):.1f} → {b['temps'].get('acpitz:temp1', float('nan')):.1f} |")
    p("")

    # Excursion of y against the time between two 100 s windows.
    base = windows.get(100, [])
    if len(base) > 3:
        p("## Excursion against time apart (from 100 s windows)\n")
        p("`|Δy|` between two 100 s averages whose centres are the stated time apart (within 5 %), over every such "
          "pair in the run. The last column is the largest excursion divided by the time apart. Each `y` carries "
          "the 100 s slope uncertainty in the table above, so the smallest entries are partly noise.\n")
        p("| Time apart (s) | Pairs | Median \\|Δy\\| (ppm) | 90th pct (ppm) | Largest (ppm) | Largest as a mean rate (ppb/s) |")
        p("| ---: | ---: | ---: | ---: | ---: | ---: |")
        for span_s in (100, 200, 300, 600, 1000, 1800, 3600, 7200):
            changes = []
            for i, a in enumerate(base):
                for b in base[i + 1:]:
                    gap = b["centre_s"] - a["centre_s"]
                    if gap > span_s * 1.05:
                        break
                    if gap >= span_s * 0.95:
                        changes.append(abs(b["y_ppm"] - a["y_ppm"]))
            if len(changes) < 3:
                continue
            p(f"| {span_s} | {len(changes)} | {quantile(changes, 0.5):.3f} | {quantile(changes, 0.9):.3f} | "
              f"{max(changes):.3f} | {max(changes) * 1000.0 / span_s:.2f} |")
        p("")

        # Straight-line fit of y against each temperature (descriptive only).
        p("## Offset against temperature (100 s windows, descriptive)\n")
        p("A straight-line fit of `y` on each sensor. The sensors are not on either crystal, the crystals lag them "
          "by unknown time constants, and a tuning-fork crystal is parabolic in temperature, so these slopes are "
          "not temperature coefficients of either part.\n")
        p("| Sensor | Slope (ppm/°C) | Correlation |")
        p("| --- | ---: | ---: |")
        for key in TEMPERATURE_COLUMNS:
            pairs = [(w["temps"][key], w["y_ppm"]) for w in base if not math.isnan(w["temps"].get(key, float("nan")))]
            if len(pairs) < 5:
                continue
            mt = sum(t for t, _ in pairs) / len(pairs)
            my = sum(y for _, y in pairs) / len(pairs)
            stt = sum((t - mt) ** 2 for t, _ in pairs)
            syy = sum((y - my) ** 2 for _, y in pairs)
            if stt == 0 or syy == 0:
                continue
            sty = sum((t - mt) * (y - my) for t, y in pairs)
            p(f"| `{key}` | {sty / stt:+.3f} | {sty / math.sqrt(stt * syy):+.2f} |")
        p("")

    lag_section(out, windows.get(60, []), temps, start0)

    with open(run + ".summary.md", "w") as handle:
        handle.write("\n".join(out) + "\n")
    print("\n".join(out))


if __name__ == "__main__":
    main()
