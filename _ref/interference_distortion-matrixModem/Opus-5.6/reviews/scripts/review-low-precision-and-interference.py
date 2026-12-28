#!/usr/bin/env python3
"""Strong interferer against low-precision DFT arithmetic: small numerical checks.

Run:  python3 -I review-low-precision-and-interference.py > review-low-precision-and-interference.out.txt
Standard library only. Emulated arithmetic, not a run of the modem.

Conventions
  x[n] = s*tone + A*exp(j(w n + phi)) + noise,  E|noise|^2 = 1 per complex sample.
  INR_in  = A^2 (0 dB = interferer power equal to noise power in the whole sampled band).
  INR_bin = INR_in * N for a rectangular window with the line on a bin centre.
  "Error ratio" = mean |computed DFT - exact DFT|^2 / (N * 1), the arithmetic error power in a
  wanted bin over the noise power there. 0.1 costs 0.41 dB and 1.0 costs 3.01 dB if the error acts
  as independent noise. Wanted bins exclude +-3 bins about the interferer. Physical leakage of the
  interferer cancels in this difference and is NOT part of the error.
"""
import cmath, math, random
from multiprocessing import Pool

TAU = 2 * math.pi
db = lambda v: 10 * math.log10(v) if v > 0 else float('-inf')
lin = lambda d: 10 ** (d / 10)

# name: (significand bits including the hidden bit, minimum normal exponent, largest finite value)
FLOATS = {
    'FP32': (24, -126, 3.4028234663852886e38),
    'FP16': (11, -14, 65504.0),
    'bfloat16': (8, -126, 3.3895313892515355e38),
    'FP8 E4M3': (4, -6, 448.0),
    'FP8 E5M2': (3, -14, 57344.0),
}
INTS = {'INT8': 127, 'INT4': 7}


def rfloat(fmt):
    p, emin, big = FLOATS[fmt]
    frexp, ldexp = math.frexp, math.ldexp

    def r(v):
        if v == 0.0:
            return 0.0
        m, e = frexp(v)                       # v = m 2^e, 0.5 <= |m| < 1
        if e - 1 < emin:                      # subnormal spacing
            y = ldexp(round(ldexp(v, p - 1 - emin)), emin - p + 1)
        else:
            y = ldexp(round(ldexp(m, p)), e - p)
        return y if -big <= y <= big else math.copysign(big, y)
    return r


def qvec(x, fmt, peak=None):
    """Quantise I and Q separately. One scale per transform, from the largest component."""
    if fmt == 'exact':
        return list(x)
    if peak is None:
        peak = max(max(abs(v.real), abs(v.imag)) for v in x)
    if fmt in INTS:
        top = INTS[fmt]
        s = top / peak
        c = lambda u: max(-top, min(top, round(u * s))) / s
    else:
        # power of two, peak in [0.5, 1): the scaling pattern of the modem's FP16 route
        e = math.frexp(peak)[1]
        r = rfloat(fmt)
        c = lambda u: math.ldexp(r(math.ldexp(u, -e)), e)
    return [complex(c(v.real), c(v.imag)) for v in x]


def roots(n, fmt='exact'):
    w = [cmath.exp(-1j * TAU * i / n) for i in range(n)]
    return qvec(w, fmt, 1.0) if fmt in INTS else ([complex(rfloat(fmt)(v.real), rfloat(fmt)(v.imag)) for v in w]
                                                  if fmt != 'exact' else w)


def signal(n, inr_db, rng, f=None, noise=1.0):
    a = math.sqrt(lin(inr_db)) if inr_db is not None else 0.0
    f = rng.random() if f is None else f
    ph = rng.random() * TAU
    g = noise * math.sqrt(.5)
    return [a * cmath.exp(1j * (TAU * f * i + ph)) + complex(rng.gauss(0, g), rng.gauss(0, g)) for i in range(n)], f


def pick_bins(n, f, count, rng):
    out = []
    while len(out) < count:
        k = rng.randrange(n)
        d = abs((k - f * n + n / 2) % n - n / 2)
        if d > 3:
            out.append(k)
    return out


def dft(x, w, k):
    n = len(x)
    return sum(x[i] * w[(k * i) % n] for i in range(n))


def dft_acc(x, w, k, r):
    """Every real product-sum rounded once (fused multiply-add into a running total)."""
    n, re, im = len(x), 0.0, 0.0
    for i in range(n):
        a, b = x[i], w[(k * i) % n]
        re = r(re + a.real * b.real)
        re = r(re - a.imag * b.imag)
        im = r(im + a.real * b.imag)
        im = r(im + a.imag * b.real)
    return complex(re, im)


def fft(x, r=None, w=None):
    """Radix-2 decimation in time. With r, every real operation result is rounded."""
    n = len(x)
    w = w or roots(n)
    bits = n.bit_length() - 1
    y = [x[int(format(i, '0%db' % bits)[::-1], 2)] for i in range(n)]
    half = 1
    while half < n:
        step = n // (2 * half)
        for start in range(0, n, 2 * half):
            for j in range(half):
                c, a, b = w[j * step], y[start + j], y[start + j + half]
                if r is None:
                    t = b * c
                    y[start + j], y[start + j + half] = a + t, a - t
                else:
                    tr = r(r(b.real * c.real) - r(b.imag * c.imag))
                    ti = r(r(b.real * c.imag) + r(b.imag * c.real))
                    y[start + j] = complex(r(a.real + tr), r(a.imag + ti))
                    y[start + j + half] = complex(r(a.real - tr), r(a.imag - ti))
        half *= 2
    return y


# ------------------------------------------------------------------ A. three separate effects
def effect_job(job):
    kind, fmt, n, inr, seed = job
    rng = random.Random(seed)
    trials = {128: 24, 256: 16, 8192: 2}[n]
    nb = {128: 24, 256: 24, 8192: 24}[n]
    if kind in ('accum', 'fft') and n == 8192:
        trials, nb = 1, 10
    exact = roots(n)
    ww = roots(n, fmt) if kind in ('coef', 'both', 'fft') else exact
    tot = cnt = 0
    for _ in range(trials):
        x, f = signal(n, inr, rng)
        ks = pick_bins(n, f, nb, rng)
        if kind == 'accum':
            pk = max(max(abs(v.real), abs(v.imag)) for v in x)
            e = math.frexp(pk)[1]
            xs = [v * 2.0 ** -e for v in x]
            r = rfloat(fmt)
            for k in ks:
                tot += abs((dft_acc(xs, exact, k, r) - dft(xs, exact, k)) * 2.0 ** e) ** 2
                cnt += 1
        elif kind == 'fft':
            pk = max(max(abs(v.real), abs(v.imag)) for v in x)
            e = math.frexp(pk)[1]
            r = rfloat(fmt)
            xs = [v * 2.0 ** -e for v in x]
            xr = [complex(r(v.real), r(v.imag)) for v in xs]
            a, b = fft(xr, r, ww), fft(xs, None, exact)
            ks = [k for k in range(n) if abs((k - f * n + n / 2) % n - n / 2) > 3]
            tot += sum(abs(a[k] - b[k]) ** 2 for k in ks) * 4.0 ** e
            cnt += len(ks)
        else:
            q = qvec(x, fmt) if kind in ('input', 'both') else x
            for k in ks:
                tot += abs(dft(q, ww, k) - dft(x, exact, k)) ** 2
                cnt += 1
    return job, tot / cnt / n


def crossing(points, target):
    """INR (dB) where the error ratio reaches target; log interpolation, linear law beyond the grid."""
    pts = sorted(points)
    for (a, ea), (b, eb) in zip(pts, pts[1:]):
        if ea < target <= eb:
            return a + (b - a) * (db(target) - db(ea)) / (db(eb) - db(ea))
    if pts[0][1] >= target:
        return float('-inf')
    return pts[-1][0] + db(target) - db(pts[-1][1])


def section_a(pool):
    print('A. INR_in (dB, whole sampled band) at which arithmetic error reaches 10% and 100% of the noise')
    print('   floor in a wanted bin. Direct DFT, one scale per transform, random line frequency.')
    print('   INR_bin on a bin centre = INR_in + 21.1 (N=128), 24.1 (N=256), 39.1 dB (N=8192).')
    print('   Effects are applied one at a time, everything else in FP64. ALWAYS = already above that')
    print('   fraction at the lowest INR on the grid (-20 dB, essentially noise alone).\n')
    grids = {'FP32': (100, 120, 140, 160), 'FP16': (40, 50, 60, 70, 80), 'bfloat16': (-20, 0, 20, 30, 40, 50, 60),
             'FP8 E4M3': (-20, -10, 0, 10, 20, 30, 40), 'FP8 E5M2': (-20, -10, 0, 10, 20, 30, 40),
             'INT8': (-20, 0, 20, 30, 40, 50, 60), 'INT4': (-20, -10, 0, 10, 20, 30, 40)}
    jobs = []
    for n in (128, 256, 8192):
        for fmt in ('FP16', 'bfloat16', 'INT8', 'INT4', 'FP8 E4M3', 'FP8 E5M2'):
            for kind in ('input', 'coef', 'both'):
                jobs += [(kind, fmt, n, i, hash_seed(kind, fmt, n, i)) for i in grids[fmt]]
        for fmt in ('FP32', 'FP16', 'bfloat16'):
            for kind in ('accum', 'fft'):
                jobs += [(kind, fmt, n, i, hash_seed(kind, fmt, n, i)) for i in grids[fmt]]
    res = {}
    for job, v in pool.imap_unordered(effect_job, jobs, chunksize=4):
        res.setdefault(job[:3], []).append((job[3], v))
    names = {'input': 'input samples only', 'coef': 'coefficients only', 'both': 'input + coefficients',
             'accum': 'running total only', 'fft': 'radix-2 FFT, all in format'}
    sh = lambda v: 'ALWAYS' if v == float('-inf') else '%.1f' % v
    print('   %-9s %-27s %16s %16s %16s' % ('format', 'effect', 'N=128 10%/100%', 'N=256 10%/100%', 'N=8192 10%/100%'))
    for fmt in ('FP32', 'FP16', 'bfloat16', 'INT8', 'INT4', 'FP8 E4M3', 'FP8 E5M2'):
        for kind in ('input', 'coef', 'both', 'accum', 'fft'):
            if (kind, fmt, 128) not in res:
                continue
            cells = ['%s / %s' % tuple(sh(crossing(res[kind, fmt, n], t)) for t in (.1, 1.)) for n in (128, 256, 8192)]
            print('   %-9s %-27s %16s %16s %16s' % (fmt, names[kind], *cells))
    print()
    print('   Error ratio (dB re noise floor) with noise alone (INR_in = -20 dB), coarse formats, N=256:')
    for fmt in ('bfloat16', 'INT8', 'INT4', 'FP8 E4M3', 'FP8 E5M2'):
        print('   %-9s input %6.1f  coefficients %6.1f  both %6.1f' % (fmt, *[db(dict(res[k, fmt, 256])[-20])
                                                                              for k in ('input', 'coef', 'both')]))
    print()


def section_a2(pool):
    print('A2. Error ratio (dB re noise floor) at the field line levels, input + coefficients, N=256:')
    inrs = (-4, 0, 4, 10, 25)
    fm = ('FP16', 'bfloat16', 'INT8', 'FP8 E4M3', 'FP8 E5M2', 'INT4')
    out = {(j[1], j[3]): v for j, v in pool.map(effect_job, [('both', f, 256, i, 3) for f in fm for i in inrs])}
    print('   %-9s' % 'INR_in' + ''.join('%9s' % ('%d dB' % i) for i in inrs))
    for f in fm:
        print('   %-9s' % f + ''.join('%9.1f' % db(out[f, i]) for i in inrs))
    print()


def hash_seed(*a):
    v = 1469598103934665603
    for ch in repr(a):
        v = ((v ^ ord(ch)) * 1099511628211) & ((1 << 64) - 1)
    return v


# ------------------------------------------------------------------ B. closed forms
def section_b():
    print('B. Closed forms that the table should follow (error taken as white).')
    print('   Integer, one scale from the largest component P, top level L: step = P/L, two components,')
    print('   error ratio = 2 (P/L)^2/12. With a constant line P = A, so ratio = INR_in / (6 L^2).')
    for fmt, top in INTS.items():
        print('   %-5s INR_in at 10%%: %.1f dB, at 100%%: %.1f dB; one impulse sets the scale at 10%% when its'
              ' peak component is %.1f x noise rms (%.1f dB), at 100%% when %.1f x (%.1f dB)' % (
                  fmt, db(.6 * top * top), db(6 * top * top), math.sqrt(.6) * top, db(.6 * top * top),
                  math.sqrt(6) * top, db(6 * top * top)))
    print('   Floating point, p significand bits: ratio about 0.18 * 4^-p * INR_in per rounded operand.')
    for fmt, (p, _, _) in FLOATS.items():
        e = .18 * 4.0 ** -p
        print('   %-9s p=%2d  relative error power %.1f dB; INR_in at 10%%: %.1f dB, 100%%: %.1f dB' % (
            fmt, p, db(e), -10 - db(e), -db(e)))
    print()


# ------------------------------------------------------------------ C. spurs
def spur_job(a):
    which, fmt, n, dith, seed = a
    rng = random.Random(seed)
    worst, white, reps = [], [], 5
    exact = roots(n)
    for t in range(reps):
        f0 = (rng.randrange(n // 8, n // 2) | 1) / n            # on a bin centre, odd bin
        x = [cmath.exp(1j * (TAU * f0 * i + .3 + t)) for i in range(n)]
        if which == 'input':
            blocks = 64 if dith else 1
            acc = [0j] * n
            for _ in range(blocks):
                if dith:
                    # noise of dith LSB rms per component added before rounding (INT) or of dith*2^-p relative
                    lsb = 1 / INTS[fmt] if fmt in INTS else 2.0 ** -FLOATS[fmt][0]
                    y = [v + complex(rng.gauss(0, dith * lsb), rng.gauss(0, dith * lsb)) for v in x]
                else:
                    y = x
                q = qvec(y, fmt, 1.0 + 5 * dith * lsb if dith else 1.0)
                e = fft([u - v for u, v in zip(q, y)])
                acc = [p + z / blocks for p, z in zip(acc, e)]
            err = acc
        else:
            w = roots(n, fmt)
            d = [u - v for u, v in zip(w, exact)]
            err = [sum(x[i] * d[(k * i) % n] for i in range(n)) for k in range(n)]
        line = round(f0 * n)
        p = [abs(v / n) ** 2 for k, v in enumerate(err) if min((k - line) % n, (line - k) % n) > 1]
        worst.append(max(p))
        white.append(sum(p) / len(p))
    return a, db(sum(worst) / reps), db(sum(white) / reps)


def section_c(pool):
    print('C. Strongest false line made by rounding, dB relative to the interferer line (dBc), against the')
    print('   mean error per bin. Pure line on a bin centre, no noise. Mean of 5 lines. A white error would')
    print('   fall 3 dB per doubling of N and its largest bin would sit about 7 to 9 dB over the mean.\n')
    fm = ('FP16', 'bfloat16', 'INT8', 'INT4', 'FP8 E4M3')
    jobs = [('input', f, n, 0, 7) for f in fm for n in (128, 256, 1024, 8192)]
    jobs += [('coef', f, n, 0, 7) for f in fm for n in (128, 256, 1024)]
    jobs += [('input', f, 1024, d, 7) for f in fm for d in (.25, .5, 1.)]
    out = {a[:4]: (w, m) for a, w, m in pool.imap_unordered(spur_job, jobs)}
    print('   %-9s %-13s' % ('format', 'rounded') + ''.join('%18s' % ('N=%d' % n) for n in (128, 256, 1024, 8192)))
    for f in fm:
        for which in ('input', 'coef'):
            print('   %-9s %-13s' % (f, 'input' if which == 'input' else 'coefficients') + ''.join(
                '%18s' % ('%.1f / %.1f' % out[which, f, n, 0]) if (which, f, n, 0) in out else '%18s' % '-'
                for n in (128, 256, 1024, 8192)))
    print('   (worst / mean, dBc)\n')
    print('   Same input rounding, N=1024, error spectrum averaged coherently over 64 blocks with independent')
    print('   Gaussian noise added before rounding (rms per component in units of the last place at full scale):')
    for f in fm:
        print('   %-9s none %.1f' % (f, out['input', f, 1024, 0][0]) + ''.join(
            '   %.2f LSB %.1f' % (d, out['input', f, 1024, d][0]) for d in (.25, .5, 1.)))
    print('   For floating point the last place shrinks with the sample, so the same rms covers more steps.\n')


# ------------------------------------------------------------------ D. scale choice, few-bit samplers
STEP = {1: None, 2: .995, 3: .586, 4: .335, 8: .0312}      # uniform mid-rise, optimum for Gaussian [Price 2016 Table 1]


def sampler(x, bits, rms):
    s = rms / math.sqrt(2)                    # per component
    if bits == 1:
        c = lambda u: math.copysign(s, u)
    else:
        d, half = STEP[bits] * s, 2 ** (bits - 1)
        c = lambda u: (max(-half, min(half - 1, math.floor(u / d))) + .5) * d
    return [complex(c(v.real), c(v.imag)) for v in x]


def taper(n):
    """4-term Blackman-Harris: line leakage below -92 dB, so only the converter's own products remain."""
    return [.35875 - .48829 * math.cos(TAU * i / n) + .14128 * math.cos(2 * TAU * i / n)
            - .01168 * math.cos(3 * TAU * i / n) for i in range(n)]


def few_job(a):
    bits, agc, inr, seed = a
    n, amp, trials = 256, .25, 400
    rng = random.Random(seed)
    w, h = roots(n), taper(n)
    g, pn, po = 0.0, [], []
    norm = 2 * amp * sum(h)
    for _ in range(trials):
        x, f = signal(n, inr, rng)
        ks = [k for k in pick_bins(n, f, 14, rng) if abs((k - f * n + n / 2) % n - n / 2) > 5]
        k = ks[0]
        s = [amp * w[(-k * i) % n] for i in range(n)]
        rms = math.sqrt(1 + (lin(inr) if inr is not None and agc == 'total' else 0))
        plus = sampler([u + v for u, v in zip(x, s)], bits, rms)
        minus = sampler([u - v for u, v in zip(x, s)], bits, rms)
        g += (dft([(u - v) * t for u, v, t in zip(plus, minus, h)], w, k) / norm).real
        q = [u * t for u, t in zip(sampler(x, bits, rms), h)]
        y = [u * t for u, t in zip(x, h)]
        for kk in ks:
            pn.append(abs(dft(q, w, kk)) ** 2)
            po.append(abs(dft(y, w, kk)) ** 2)
    g2 = db((g / trials) ** 2)
    mid = lambda v: sorted(v)[len(v) // 2]
    return a, db(sum(pn) / sum(po)) - g2, db(mid(pn) / mid(po)) - g2


def section_d(pool):
    print('D. Loss of a weak tone (dB) through a coarse sampler in noise plus one line, against the same data')
    print('   unquantised. I and Q sampled separately, N=256, random line frequency, Blackman-Harris taper on both')
    print('   sides so that physical leakage is absent. Steps are the Gaussian optimum of Price Table 1.')
    print('   Mean bin counts the harmonics and mixing products the converter makes; median bin lies between them.')
    print('   Gain set on total power (AGC) or held on the noise alone (line clips). Statistical error ~0.2 dB.\n')
    inrs = (None, -10, 0, 10, 20, 30, 40)
    jobs = [(b, g, i, hash_seed(b, g, i)) for b in STEP for g in ('total', 'noise') for i in inrs]
    out = {a[:3]: (v, m) for a, v, m in pool.imap_unordered(few_job, jobs)}
    print('   %-5s %-12s' % ('bits', 'gain set on') + ''.join('%14s' % ('no line' if i is None else '%d dB' % i) for i in inrs))
    for b in STEP:
        for g in ('total', 'noise'):
            if b == 1 and g == 'noise':
                continue
            print('   %-5d %-12s' % (b, g if b > 1 else 'any') + ''.join('%14s' % ('%.1f / %.1f' % out[b, g, i]) for i in inrs))
    print('   (mean bin / median bin)\n')


def impulse_job(a):
    fmt, clip, peak_db, seed = a
    rng = random.Random(seed)
    n, amp = 256, .25
    w = roots(n)
    g = pn = c = 0
    top = INTS[fmt]
    for _ in range(300):
        x, _f = signal(n, None, rng)
        at = rng.randrange(n)
        if peak_db is not None:
            x[at] += math.sqrt(lin(peak_db)) * cmath.exp(1j * rng.random() * TAU)
        k = rng.randrange(n)
        s = [amp * w[(-k * i) % n] for i in range(n)]
        if clip:
            peak = clip * math.sqrt(.5)
        else:
            peak = max(max(abs(v.real), abs(v.imag)) for v in x)
        plus = qvec([u + v for u, v in zip(x, s)], fmt, peak)
        minus = qvec([u - v for u, v in zip(x, s)], fmt, peak)
        g += (dft([u - v for u, v in zip(plus, minus)], w, k) / (2 * amp * n)).real
        q = qvec(x, fmt, peak)
        for kk in range(3, n, 21):
            pn += abs(dft(q, w, kk)) ** 2 / n
            c += 1
    return a, db(pn / c) - db((g / 300) ** 2)


def section_d2(pool):
    print('D2. One impulse per 256-sample block instead of a line. Loss (dB) against noise alone in exact arithmetic.')
    peaks = (None, 10, 20, 30, 40, 50)
    rules = ((0, 'largest component'), (3, 'clip at 3 rms'), (4, 'clip at 4 rms'))
    out = dict(pool.map(impulse_job, [(f, r, p, hash_seed(f, r, p)) for f in INTS for r, _ in rules for p in peaks]))
    out = {a[:3]: v for a, v in out.items()}
    print('    %-5s %-19s' % ('', 'scale from') + ''.join('%9s' % ('none' if p is None else '%d dB' % p) for p in peaks))
    for f in INTS:
        for r, name in rules:
            print('    %-5s %-19s' % (f, name) + ''.join('%9.2f' % out[f, r, p] for p in peaks))
    print('    impulse left in, exact arithmetic' + ''.join('%9.2f' % db(1 + (lin(p) / 256 if p is not None else 0)) for p in peaks))
    print('    (level = impulse sample power over mean noise power; rms is per component)\n')


# ------------------------------------------------------------------ E. field levels and guards
def section_e():
    print('E. Field line levels turned into INR_in. Line on a bin centre of an N-point rectangular transform.')
    print('   Level is quoted over the MEDIAN bin; for Gaussian noise median = ln2 x mean (-1.6 dB).')
    for name, n, lv in (('JO-97, 25 dB over the typical bin, 64 ms at 8 kHz', 512, 25),
                        ('0.5 s windows, 30 dB (window loss ignored)', 4000, 30),
                        ('16 ms look, 48 dB, for comparison', 128, 48)):
        inr = lv - 1.6 - db(n)
        print('   %-52s INR_in = %6.1f dB; error/noise: FP16 %.0f dB, INT8 %.0f dB, INT4 %.0f dB' % (
            name, inr, *[db(lin(inr)) + v for v in (db(.18 * 4.0 ** -11), -db(6 * 127 ** 2), -db(6 * 49))]))
    print('   These neglect the noise contribution to the peak. Section A lists the simulated error with noise')
    print('   alone, which governs integer formats at such low INR. A noise band narrower than the sample rate raises INR in that band accordingly.\n')

    print('   Source-code guards restated as levels (512 samples, zero-padded to 1024, median over 176 bins):')
    lim = 4096 / 1.0
    print('   Rolling long-hold shader: hands a batch to the CPU when a bin exceeds 4096 x (median/ln2) = %.1f dB' % db(lim))
    print('   over the mean noise bin, i.e. INR_in above %.1f dB for a line on a bin centre.' % (db(lim) - db(512)))
    rng = random.Random(11)
    u = 2.0 ** -24
    gam = 128 * u / (1 - 128 * u)
    print('   Matrix DFT rows go to cuFFT when the median reference amplitude is below the error budget:')
    print('   %8s %26s %26s' % ('INR_in', 'compensated FP16: exposure', 'bounded INT8: exposure'))
    for inr in (None, 0, 10, 20, 30, 40, 50, 60, 70):
        ec = eb = 0.0
        for _ in range(12):
            x, _f = signal(512, inr, rng, f=rng.randrange(80, 110) / 512)
            med = math.sqrt(512 * math.log(2))
            pk = max(max(abs(v.real), abs(v.imag)) for v in x)
            sc = 2.0 ** -math.frexp(pk)[1]
            l1 = sum(abs(v.real) + abs(v.imag) for v in x)
            ec += (med * sc / ((l1 * sc + 1) * 2.0 ** -16 * 64)) ** 2 / 12
            q = 2.0 ** -21
            s2 = 2.0 ** -math.frexp(l1)[1]
            comp = q * math.sqrt(2) * l1 * s2 + 32 * q + u * l1 * s2 + (gam + 256 * u) * l1 * s2
            eb += (med * s2 / (math.sqrt(2) * comp * 16)) ** 2 / 12
        print('   %8s %26s %26s' % ('none' if inr is None else '%d dB' % inr,
                                    'kept below %.0f' % ec if ec >= 1 else 'never kept',
                                    'kept below %.0f' % eb if eb >= 1 else 'never kept'))
    print('   Exposure is tones x cells of the coherent word passed to the guard. A large value there means the')
    print('   row is computed by FFT instead: throughput is lost, not the word.\n')


# ------------------------------------------------------------------ F. noncoherent build-up
def section_f():
    print('F. A fixed false line of power r (relative to the noise in its bin) against the scatter of an L-look')
    print('   energy sum: bias/scatter = r sqrt(L). Level r at which it equals one standard deviation:')
    for looks in (16, 320, 1000, 4000, 15000):
        print('   L=%6d  r = %.1f dB' % (looks, -db(math.sqrt(looks))))
    print()


# ------------------------------------------------------------------ G. split operands
def split_job(a):
    inr, seed = a
    rng = random.Random(seed)
    n, k, s = 256, 0, 2048.0
    h, r32 = rfloat('FP16'), rfloat('FP32')
    w = roots(n)
    tot = c = 0
    for _ in range(6):
        x, f = signal(n, inr, rng)
        e = 2.0 ** -math.frexp(max(max(abs(v.real), abs(v.imag)) for v in x))[1]
        x = [complex(r32(v.real * e), r32(v.imag * e)) for v in x]
        cut = lambda v: (h(v), h((v - h(v)) * s))
        for k in pick_bins(n, f, 8, rng):
            main, corr, one = [0., 0.], [0., 0.], [0., 0.]
            for i in range(n):
                b = w[(k * i) % n]
                for out, (p, q) in ((0, (x[i].real, b.real)), (0, (-x[i].imag, b.imag)),
                                    (1, (x[i].real, b.imag)), (1, (x[i].imag, b.real))):
                    ph, pl = cut(p)
                    qh, ql = cut(q)
                    main[out] = r32(main[out] + ph * qh)
                    corr[out] = r32(corr[out] + ph * ql)
                    corr[out] = r32(corr[out] + pl * qh)
            ref = dft(x, w, k)
            tot += abs(complex(main[0] + corr[0] / s, main[1] + corr[1] / s) - ref) ** 2 / e / e / n
            c += 1
    return inr, db(tot / c)


def section_g(pool):
    print('G. FP16 pairs (value + residual x 2^11, cross terms kept, FP32 accumulation), N=256 direct DFT:')
    for inr, v in pool.map(split_job, [(i, 5 + i) for i in (60, 80, 100, 120)]):
        print('   INR_in %4d dB: error %.1f dB re noise floor' % (inr, v))
    print('   Plain FP16 at 60 dB, closed form: %.1f dB (two operands).' % (60 + db(2 * .18 * 4.0 ** -11)))


# ------------------------------------------------------------------ H. what exact arithmetic does anyway
def section_h():
    print()
    print('H. Not arithmetic: leakage of the untapered 512-sample transform at half-bin offset, exact arithmetic.')
    print('   Leakage power over noise at d bins = INR_in / (N sin^2(pi d / N)). Bins are 15.625 Hz apart.')
    n = 512
    for lv in (25, 30, 40, 50, 60):
        inr = lin(lv - 1.6) / n
        reach = lambda t: sum(1 for d in range(1, n // 2) if inr / (n * math.sin(math.pi * (d - .5) / n) ** 2) >= t)
        leak = sorted(inr / (n * math.sin(math.pi * (d + .5) / n) ** 2) for d in range(n))
        med = leak[n // 2]
        print('   line %2d dB over the median bin (INR_in %5.1f dB): leakage >= noise within +-%d bins, >= 10%% within'
              ' +-%d bins; at the median bin it is %.1f dB re noise' % (lv, db(inr), reach(1), reach(.1), db(med)))


# ------------------------------------------------------------------ I. 4-bit ADPCM audio ahead of everything
def adpcm_job(a):
    """IMA-style 4-bit ADPCM. Step table generated as 7 x 1.1^i (0..88), index moves -1 or +2/4/6/8."""
    inr, band, seed = a
    rng = random.Random(seed)
    n, blocks = 1024, 24
    steps = [min(32767, round(7 * 1.1 ** i)) for i in range(89)]
    move = [-1, -1, -1, -1, 2, 4, 6, 8]
    total = n * (blocks + 1)
    # real audio at 12 kHz: white noise, or noise limited to 300-2700 Hz by a windowed-sinc filter
    raw = [rng.gauss(0, 1) for _ in range(total + 256)]
    if band:
        taps = []
        for i in range(-128, 129):
            t = lambda fc: 2 * fc / 12000 if i == 0 else math.sin(TAU * fc / 12000 * i) / (math.pi * i)
            taps.append((t(2700) - t(300)) * (.5 + .5 * math.cos(math.pi * i / 129)))
        noise = [sum(taps[j] * raw[i + j] for j in range(0, 257)) for i in range(total)]
    else:
        noise = raw[:total]
    var = sum(v * v for v in noise) / total
    f = 1000.0 + rng.random() * 11.7
    amp = math.sqrt(2 * var * lin(inr)) if inr is not None else 0.0
    x = [v + amp * math.sin(TAU * f / 12000 * i) for i, v in enumerate(noise)]
    gain = 3000 / math.sqrt(sum(v * v for v in x) / total)
    pred = idx = 0
    err = []
    for v in x:
        t = max(-32768, min(32767, round(v * gain)))
        st, d = steps[idx], t - pred
        c = min(7, int(abs(d) * 4 / st))
        dq = (st >> 3) + (st if c & 4 else 0) + (st >> 1 if c & 2 else 0) + (st >> 2 if c & 1 else 0)
        pred = max(-32768, min(32767, pred + (dq if d >= 0 else -dq)))
        idx = max(0, min(88, idx + move[c]))
        err.append((pred - t) / gain)
    lo, hi = 400 * n // 12000, 2600 * n // 12000
    h = taper(n)
    pe = pn = 0.0
    w = roots(n)
    for b in range(1, blocks + 1):
        e = fft([err[b * n + i] * h[i] for i in range(n)], None, w)
        z = fft([noise[b * n + i] * h[i] for i in range(n)], None, w)
        for k in range(lo, hi):
            if abs(k - f * n / 12000) > 5:
                pe += abs(e[k]) ** 2
                pn += abs(z[k]) ** 2
    return (inr, band), db(pe / pn)


def section_i(pool):
    print()
    print('I. 4-bit ADPCM audio (IMA rules, approximate step table, real 12 kHz, rms 3000 of 32767): codec error')
    print('   over the noise in 400-2600 Hz away from the line. INR here is line power over all noise power.')
    inrs = (None, 0, 10, 20, 30, 40)
    out = dict(pool.map(adpcm_job, [(i, b, 31 + b) for i in inrs for b in (0, 1)]))
    print('   %-22s' % 'noise shape' + ''.join('%9s' % ('no line' if i is None else '%d dB' % i) for i in inrs))
    for b, name in ((0, 'white to 6 kHz'), (1, '300-2700 Hz only')):
        print('   %-22s' % name + ''.join('%9.1f' % out[i, b] for i in inrs))


if __name__ == '__main__':
    with Pool(8) as pool:
        section_a(pool)
        section_a2(pool)
        section_b()
        section_c(pool)
        section_d(pool)
        section_d2(pool)
        section_e()
        section_f()
        section_g(pool)
    section_h()
    with Pool(8) as pool:
        section_i(pool)
