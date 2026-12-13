#!/usr/bin/env python3
"""Digitize the IC-705 key-down drift waterfall (AB4OJ/VA7OJ IC-705 test report, Fig. 53).

Source figure: A. Farson VA7OJ/AB4OJ, "IC-705 User Evaluation & Test Report", Test 31
"Short-Term Frequency Stability Test", Figure 53 "Short-term frequency drift at 432.1 MHz"
(https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf, page 53).  Stated conditions: IC-705
keyed continuously for 7 minutes, RTTY, 10 W, 432.1 MHz, HP 8563E spectrum analyzer clocked
from a GPS-derived 10 MHz lab standard, screen-capture waterfall, 7 Nov 2020, one unit.

This is a LITERATURE CHECK, not a project measurement.  It reads a rasterised copy of the
published page (pdftoppm -f 53 -l 53 -r 330 705notes.pdf out  ->  out-53.ppm) and finds, for
each waterfall row, the centroid of the hottest pixels of the colour-mapped trace.  The image
is not kept in the repository; pass its path as argv[1].

Axis calibration:
  x: the waterfall and the spectrum plot under it share one frequency axis labelled
     -50 ... +50 "delta f Hz"; left waterfall edge = -50 Hz, right edge = +50 Hz.
  y: time labels 15:20 (top) ... 15:27 (bottom).  The report text says the transmitter was
     "keyed continuously for 7 minutes" and the trace fills the waterfall from the first to
     the last row, so the nominal scale is (all waterfall rows) = 420 s.  The seven printed
     time labels (15:20 ... 15:27) span only about 86 % of the height, which would make the
     full height about 486 s; that alternative is reported as the time-scale uncertainty.
     Every rate below scales inversely with the assumed duration.

Limits: one unit, one run, read from a colour waterfall (trace width a few Hz, 8-bit JPEG
inside a PDF).  Offsets are relative to the analyzer centre (fo = 432.100 MHz), so the
absolute offset includes the radio's static calibration error; only changes are meaningful.

Stdlib only; run with:  python3 -I ic705_ab4oj_fig53_digitize.py /path/to/out-53.ppm
"""
import sys

CARRIER_HZ = 432.1e6
DURATION_S_NOMINAL = 7 * 60.0
DURATION_S_ALT = 7 * 60.0 / 0.864   # if the 15:20..15:27 labels span 86.4 % of the height


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    pos = 0
    tokens = []
    while len(tokens) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            while data[pos:pos + 1] != b"\n":
                pos += 1
            continue
        start = pos
        while not data[pos:pos + 1].isspace():
            pos += 1
        tokens.append(data[start:pos])
    pos += 1
    assert tokens[0] == b"P6" and tokens[3] == b"255", tokens
    return int(tokens[1]), int(tokens[2]), data, pos


def main():
    path = sys.argv[1]
    w, h, data, off = read_ppm(path)

    def px(x, y):
        i = off + 3 * (y * w + x)
        return data[i], data[i + 1], data[i + 2]

    def is_wf_background(r, g, b):
        # waterfall noise floor: saturated blue
        return b > 90 and r < 80 and b > g + 40

    # 1. Waterfall rows: a row belongs to the waterfall when most of its pixels between
    #    20 % and 70 % of the page width are waterfall-blue.
    xa, xb = int(0.22 * w), int(0.70 * w)
    rows = []
    for y in range(h):
        n = 0
        for x in range(xa, xb, 4):
            if is_wf_background(*px(x, y)):
                n += 1
        if n > 0.6 * ((xb - xa) / 4):
            rows.append(y)
    runs = []
    start = prev = rows[0]
    for y in rows[1:]:
        if y - prev > 4:
            runs.append((start, prev))
            start = y
        prev = y
    runs.append((start, prev))
    y0, y1 = max(runs, key=lambda r: r[1] - r[0])

    # 2. Waterfall columns: contiguous non-black span around the page centre on a middle row.
    ymid = (y0 + y1) // 2

    def lit(x, y):
        r, g, b = px(x, y)
        return (r + g + b) > 60

    xc = w // 2
    x0 = xc
    while x0 > 0 and (lit(x0 - 1, ymid) or lit(x0 - 2, ymid) or lit(x0 - 3, ymid)):
        x0 -= 1
    x1 = xc
    while x1 < w - 1 and (lit(x1 + 1, ymid) or lit(x1 + 2, ymid) or lit(x1 + 3, ymid)):
        x1 += 1
    hz_per_px = 100.0 / (x1 - x0)
    print("# image %dx%d; waterfall rows %d..%d (%d rows), columns %d..%d (%d px = 100 Hz, %.4f Hz/px)"
          % (w, h, y0, y1, y1 - y0 + 1, x0, x1, x1 - x0, hz_per_px))

    # 3. Trace: per row, centroid of the hottest pixels; heat = R - B (blue < cyan < green <
    #    yellow < orange < red on the colour bar).
    trace = []
    for y in range(y0, y1 + 1):
        heats = []
        for x in range(x0, x1 + 1):
            r, g, b = px(x, y)
            heats.append(r - b)
        hmax = max(heats)
        thr = hmax - 60
        sw = sx = 0.0
        for k, v in enumerate(heats):
            if v > thr:
                wgt = v - thr
                sw += wgt
                sx += wgt * (x0 + k)
        trace.append((-50.0 + (sx / sw - x0) * hz_per_px, hmax))
    n = len(trace)

    def smooth(i, half=3):
        seg = [v for v, _ in trace[max(0, i - half):i + half + 1]]
        return sum(seg) / len(seg)

    def report(duration, label):
        s_per_row = duration / (n - 1)
        print("\n## time scale: %s: %.0f s over %d rows (%.3f s/row)" % (label, duration, n, s_per_row))
        print("# t_s  offset_Hz  offset_ppb  trace_heat")
        step = max(1, n // 28)
        pts = []
        idx = list(range(0, n, step))
        if idx[-1] != n - 1:
            idx.append(n - 1)
        for i in idx:
            f = smooth(i)
            t = i * s_per_row
            pts.append((t, f))
            print("%5.0f  %8.1f  %9.1f  %4d" % (t, f, f / CARRIER_HZ * 1e9, trace[i][1]))
        allpts = [(i * s_per_row, smooth(i)) for i in range(n)]
        fmax = max(allpts, key=lambda p: p[1])
        fmin = min(allpts, key=lambda p: p[1])
        fstart, fend = allpts[0], allpts[-1]
        print("# start %+.1f Hz (t=0); maximum %+.1f Hz at t=%.0f s; end %+.1f Hz at t=%.0f s"
              % (fstart[1], fmax[1], fmax[0], fend[1], fend[0]))
        pp = fmax[1] - fmin[1]
        print("# peak-to-peak excursion %.1f Hz = %.0f ppb (%.3f ppm) within the capture"
              % (pp, pp / CARRIER_HZ * 1e9, pp / CARRIER_HZ * 1e6))
        if fmax[0] > fstart[0]:
            rise = (fmax[1] - fstart[1]) / (fmax[0] - fstart[0])
            print("# start->maximum secant: %+.3f Hz/s = %+.2f ppb/s over %.0f s"
                  % (rise, rise / CARRIER_HZ * 1e9, fmax[0] - fstart[0]))
        if fend[0] > fmax[0]:
            fall = (fend[1] - fmax[1]) / (fend[0] - fmax[0])
            print("# maximum->end secant: %+.3f Hz/s = %+.2f ppb/s over %.0f s"
                  % (fall, fall / CARRIER_HZ * 1e9, fend[0] - fmax[0]))
        for win in (30.0, 60.0, 120.0, 300.0):
            k = int(round(win / s_per_row))
            best = None
            for i in range(0, n - k):
                rate = (smooth(i + k) - smooth(i)) / (k * s_per_row)
                if best is None or abs(rate) > abs(best[0]):
                    best = (rate, i * s_per_row)
            if best:
                print("# steepest %3.0f s secant: %+.3f Hz/s = %+.2f ppb/s (window starts t=%.0f s)"
                      % (win, best[0], best[0] / CARRIER_HZ * 1e9, best[1]))
        for win in (60.0, 300.0):
            k = int(round(win / s_per_row))
            best = None
            for i in range(0, n - k):
                seg = [smooth(j) for j in range(i, i + k + 1)]
                exc = max(seg) - min(seg)
                if best is None or exc > best[0]:
                    best = (exc, i * s_per_row)
            if best:
                print("# largest excursion in any %3.0f s window: %.1f Hz = %.0f ppb (window starts t=%.0f s)"
                      % (win, best[0], best[0] / CARRIER_HZ * 1e9, best[1]))

    report(DURATION_S_NOMINAL, "nominal (report text: 7 min key-down fills the waterfall)")
    report(DURATION_S_ALT, "alternative (15:20..15:27 labels span 86.4 % of the height)")


if __name__ == "__main__":
    main()
