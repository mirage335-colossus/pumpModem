#!/usr/bin/env python3
"""30-ook-detection-limits.py -- THEORETICAL calculations for Morse (CW/OOK)
reception: element energy versus speed, per-element detection error limits,
filter-induced mark-length distortion, fading time scales, LEO-satellite
Doppler and long-path/short-path echo delays.

Everything printed here is THEORETICAL (derived from stated models), not
measured.  Python 3 standard library only.  Run:  python3 -I 30-ook-detection-limits.py

Conventions and assumptions (read before using any number)
-----------------------------------------------------------
* Timing: PARIS convention, 50 dot units per word, dot Td = 1.2/WPM s; dash =
  3 Td; intra-character gap 1 Td, inter-character 3 Td, inter-word 7 Td
  (ITU-R M.1677-1 element ratios).  PARIS key-down duty = 22/50 units.
* Power: C = KEY-DOWN carrier power; N0 = one-sided noise PSD.
  SNR2500 = C/(N0*2500 Hz) (the WSJT-style reference bandwidth).
  Ed = C*Td is the energy of ONE dot, so Ed/N0 [dB] = SNR2500 + 10log10(2500*Td).
  Average-power SNR over PARIS text is 10log10(22/50) = -3.57 dB lower.
* Detection problem: one unit-length element, mark (energy Ed) versus space
  (no signal), equal priors, white Gaussian noise, PERFECT timing and
  frequency knowledge (genie-aided; real decoders must also acquire timing,
  speed and pitch, so these are optimistic bounds for the element decision).
  Element error rate Pe = (P_miss + P_false)/2 at the error-minimising
  threshold.  Character/word error rates and language context are not
  modelled; a dash carries 3x the energy of a dot (+4.77 dB).
* Detectors:
  coh      coherent matched filter (known phase and amplitude):
           Pe = Q(sqrt(Ed/(2 N0))).
  nc-M     noncoherent (envelope/energy) detection: ideal pre-detection
           filter followed by square-law detection and integration of
           M = round(B*Td) independent complex samples (M = 1 is the
           noncoherent matched filter; M > 1 models a practical filter of
           noise bandwidth B wider than 1/Td).  Statistic is (non)central
           chi-square with 2M degrees of freedom (Marcum; Swerling).
  ray-M    as nc-M but the element amplitude is Rayleigh distributed (slow
           fading: constant within the element, independent between
           elements; mean energy Ed).  Closed form (Swerling I type).
* Ideal rectangular filters capture all signal energy; a real 'matched'
  filter loses ~0.5-1 dB, real filter shapes are not rectangular, and
  'independent samples = B*Td' is an approximation.
* Mark-length distortion: rectangular keyed envelope (instantaneous edges)
  through a Gaussian filter (no ringing; best case) or an ideal brick-wall
  filter (Gibbs ringing; worst-case shape) of full -3 dB bandwidth B centred
  on the tone; output envelope compared with a fixed threshold theta (fraction
  of the steady key-down amplitude at nominal level) while the signal level
  is scaled by g (fading or AGC error).  Noise is not included here.
* Fading time scales: Rayleigh envelope level-crossing rate N(rho) =
  sqrt(beta/pi)*rho*exp(-rho^2), beta = (2*pi*sigma_D)^2, sigma_D = rms
  Doppler spread; average fade duration AFD = (exp(rho^2)-1)/N(rho) (Rice;
  Jakes).  HF: Gaussian Doppler spectrum with '2-sigma' width S (ITU-R
  F.1487 convention) => sigma_D = S/2.  Mobile VHF/UHF: Clarke/Jakes
  isotropic scattering, sigma_D = f_m/sqrt(2), f_m = v/lambda.
* LEO Doppler: circular orbit, spherical non-rotating Earth, pass through the
  zenith (maximum rate), receiver at sea level.
* Long-path/short-path: LP - SP delay = (L_rtw - 2 d)/v with the measured
  round-the-world group delay ~138 ms (Nature 1928 / IK3XTV QEX 2016) taken
  as L_rtw/v; real paths differ with hop geometry and ducting.
"""
import math

LOG10 = math.log10


def db(x):
    return 10.0 * LOG10(x)


def undb(x):
    return 10.0 ** (x / 10.0)


# ---------------------------------------------------------------- statistics
def qfunc(x):
    return 0.5 * math.erfc(x / math.sqrt(2.0))


def q_upper_int(n, x):
    """Regularized upper incomplete gamma Q(n, x) for integer n >= 1."""
    if n <= 0:
        return 0.0
    if x <= 0.0:
        return 1.0
    # sum_{k<n} x^k e^-x / k! in log space
    s = 0.0
    lt = -x
    for k in range(n):
        if k > 0:
            lt += math.log(x) - math.log(k)
        s += math.exp(lt)
    return min(1.0, s)


def p_lower_int(n, x):
    """Regularized lower incomplete gamma P(n, x) for integer n >= 1, accurate
    for small x via the series e^-x sum_{k>=n} x^k/k!."""
    if n <= 0:
        return 1.0
    if x <= 0.0:
        return 0.0
    if x > n:
        return 1.0 - q_upper_int(n, x)
    lt = -x + n * math.log(x) - math.lgamma(n + 1)
    s = 0.0
    k = n
    while True:
        term = math.exp(lt)
        s += term
        k += 1
        lt += math.log(x) - math.log(k)
        if term < 1e-18 * s or k > n + 2000:
            break
    return min(1.0, s)


def ncx2_sf(m, lam, y):
    """P(Y > y), Y ~ noncentral chi-square with 2m dof, noncentrality lam
    (sigma^2 = 1 per real component).  Poisson mixture with incremental
    upper incomplete gamma."""
    if lam <= 0.0:
        return q_upper_int(m, y / 2.0)
    x = y / 2.0
    mu = lam / 2.0
    if lam > 3000.0:  # normal approximation, only used far from threshold
        mean = 2 * m + lam
        sd = math.sqrt(4 * m + 4 * lam)
        return 1.0 - qfunc((mean - y) / sd)
    jmax = int(mu + 12.0 * math.sqrt(mu) + 60)
    q = q_upper_int(m, x)
    total = 0.0
    for j in range(jmax + 1):
        w = math.exp(-mu + (j * math.log(mu) if j else 0.0) - math.lgamma(j + 1))
        total += w * q
        a = m + j
        # Q(a+1, x) = Q(a, x) + x^a e^-x / a!
        q += math.exp(a * math.log(x) - x - math.lgamma(a + 1)) if x > 0 else 0.0
        q = min(q, 1.0)
    return min(1.0, total)


def ray_sf(m, ebar, y):
    """P(Y > y) when the element amplitude is Rayleigh (complex Gaussian with
    mean energy ebar = Ebar/N0) and constant over the m samples."""
    c = 1.0 + ebar
    if m == 1:
        return math.exp(-y / (2.0 * c))
    n = m - 1
    b = 1.0 - 1.0 / c
    term = math.exp(-y / (2.0 * c) - n * math.log(b)) * p_lower_int(n, y * b / 2.0) \
        if b > 0 else 0.0
    return min(1.0, q_upper_int(n, y / 2.0) + term)


def pe_min(sf_signal, m, lo=1e-3, hi=None):
    """Minimise (Pfa + Pmiss)/2 over threshold y (golden section on log y)."""
    if hi is None:
        hi = 4.0 * m + 400.0

    def pe(y):
        pfa = q_upper_int(m, y / 2.0)
        pm = 1.0 - sf_signal(y)
        return 0.5 * (pfa + pm)

    # coarse scan first: Pe(y) has 0.5 plateaus at both ends, which would
    # mislead a bare golden-section search; then refine around the minimum
    la, lb = math.log(lo), math.log(hi)
    ngrid = 240
    grid = [la + (lb - la) * i / ngrid for i in range(ngrid + 1)]
    vals = [pe(math.exp(u)) for u in grid]
    i0 = min(range(len(vals)), key=vals.__getitem__)
    a = grid[max(0, i0 - 1)]
    b = grid[min(ngrid, i0 + 1)]
    gr = (math.sqrt(5) - 1) / 2
    c1 = b - gr * (b - a)
    c2 = a + gr * (b - a)
    f1, f2 = pe(math.exp(c1)), pe(math.exp(c2))
    for _ in range(40):
        if f1 < f2:
            b, c2, f2 = c2, c1, f1
            c1 = b - gr * (b - a)
            f1 = pe(math.exp(c1))
        else:
            a, c1, f1 = c1, c2, f2
            c2 = a + gr * (b - a)
            f2 = pe(math.exp(c2))
    return min(f1, f2, vals[i0])


def pe_detector(kind, m, ednodb):
    e = undb(ednodb)
    if kind == 'coh':
        return qfunc(math.sqrt(e / 2.0))
    if kind == 'nc':
        return pe_min(lambda y: ncx2_sf(m, 2.0 * e, y), m)
    if kind == 'ray':
        return pe_min(lambda y: ray_sf(m, e, y), m, hi=4.0 * m + 400.0 + 40.0 * e)
    raise ValueError(kind)


_REQ = {}


def required_ednodb(kind, m, target, lo=-10.0, hi=50.0):
    key = (kind, m, target)
    if key in _REQ:
        return _REQ[key]
    if pe_detector(kind, m, hi) > target:
        return float('inf')
    for _ in range(26):
        mid = 0.5 * (lo + hi)
        if pe_detector(kind, m, mid) > target:
            lo = mid
        else:
            hi = mid
    _REQ[key] = 0.5 * (lo + hi)
    return _REQ[key]


# ---------------------------------------------------------------- filters
def si(x):
    """Sine integral Si(x)."""
    ax = abs(x)
    if ax <= 12.0:
        s, term, k = 0.0, ax, 0
        while True:
            t = term / (2 * k + 1)
            s += t
            k += 1
            term *= -ax * ax / ((2 * k) * (2 * k + 1))
            if abs(term) < 1e-17:
                break
        r = s
    else:
        # asymptotic auxiliary functions
        f = g = 0.0
        tf, tg = 1.0 / ax, 1.0 / (ax * ax)
        for k in range(1, 8):
            f += tf
            g += tg
            tf *= -(2 * k) * (2 * k - 1) / (ax * ax)
            tg *= -(2 * k + 1) * (2 * k) / (ax * ax)
        r = math.pi / 2 - f * math.cos(ax) - g * math.sin(ax)
    return r if x >= 0 else -r


def envelope(t, td, bw, shape):
    """Envelope of a rectangular dot [0, td] after a filter of full -3 dB
    bandwidth bw (Hz) centred on the tone (baseband half-width bw/2)."""
    if shape == 'gauss':
        st = 0.265 / bw          # sigma_t for -3 dB full width bw
        ph = lambda u: 0.5 * math.erfc(-u / math.sqrt(2.0))
        return ph(t / st) - ph((t - td) / st)
    fc = bw / 2.0                # brick wall, cutoff fc
    return (si(2 * math.pi * fc * t) - si(2 * math.pi * fc * (t - td))) / math.pi


def mark_stats(td, bw, shape, theta, g):
    """Return (measured mark length / td, number of separate marks, peak)."""
    pre = 6.0 / bw
    n = 6000
    t0, t1 = -pre, td + pre
    dt = (t1 - t0) / n
    above = False
    length = 0.0
    segs = 0
    peak = 0.0
    for i in range(n + 1):
        t = t0 + i * dt
        v = g * abs(envelope(t, td, bw, shape))
        peak = max(peak, v)
        a = v > theta
        if a:
            length += dt
            if not above:
                segs += 1
        above = a
    return length / td, segs, peak


# ---------------------------------------------------------------- printing
def main():
    wpms = [5, 10, 15, 20, 25, 30, 35, 40]
    print(__doc__.split('Conventions')[0].strip())
    print()
    print('Table 1 - timing and energy scaling (PARIS).  B = 1/Td baud; '
          'necessary bandwidth BK per 47 CFR 2.202 / ITU-R SM.1138 (K=3 non-fading, 5 fading).')
    print(' WPM   Td(ms)  dash(ms)  word(s)  10log(2500*Td)  1/Td(Hz)  3B(Hz)  5B(Hz)')
    for w in wpms:
        td = 1.2 / w
        print('%4d  %7.1f  %8.1f  %7.2f  %14.2f  %8.1f  %6.0f  %6.0f'
              % (w, td * 1e3, 3e3 * td, 50 * td, db(2500 * td), 1 / td, 3 / td, 5 / td))
    print('PARIS key-down duty 22/50 -> average/key-down power = %.2f dB' % db(22 / 50))

    targets = [1e-1, 1e-2, 1e-3]
    print('\nTable 2 - required Ed/N0 (dB, energy of ONE dot) for element error '
          'rate Pe (theoretical, perfect timing)')
    dets = [('coh', 1), ('nc', 1), ('nc', 2), ('nc', 5), ('nc', 10), ('nc', 30),
            ('nc', 150), ('ray', 1), ('ray', 5), ('ray', 30)]
    print('   Pe     ' + ''.join('%9s' % ('%s-%d' % d if d[0] != 'coh' else 'coh')
                                 for d in dets))
    req = {}
    for p in targets:
        row = []
        for d in dets:
            r = required_ednodb(d[0], d[1], p)
            req[(d, p)] = r
            row.append(r)
        print('%7.0e  ' % p + ''.join('%9.2f' % r for r in row))
    print('(nc-M: M = B*Td independent samples; e.g. 20 WPM (Td=60 ms): '
          'B=100 Hz -> M=6, 250 Hz -> 15, 500 Hz -> 30, 2500 Hz -> 150)')

    print('\nTable 3 - required KEY-DOWN SNR in 2500 Hz (dB) versus speed '
          '(theoretical; add 3.57 dB to quote average power over PARIS text)')
    cols = [('coh', None), ('nc', None), ('nc', 100), ('nc', 250), ('nc', 500),
            ('ray', None), ('ray', 500)]
    names = ['coh', 'nc-MF', 'nc-100Hz', 'nc-250Hz', 'nc-500Hz', 'ray-MF', 'ray-500Hz']
    for p in targets:
        print(' Pe=%.0e   WPM ' % p + ''.join('%10s' % n for n in names))
        for w in wpms:
            td = 1.2 / w
            row = []
            for kind, bw in cols:
                m = 1 if bw is None else max(1, int(round(bw * td)))
                r = required_ednodb(kind, m, p)
                row.append(r - db(2500 * td))
            print('            %3d ' % w + ''.join('%10.2f' % r for r in row))

    print('\nTable 4 - per-dot Ed/N0 implied by quoted thresholds (theoretical '
          'conversion only)')
    print(' WPM  Ed/N0 at SNR2500=-18 dB   Ed/N0 at RBN floor (4 dB in 500 Hz, key-down)')
    for w in wpms:
        td = 1.2 / w
        print('%4d  %24.2f   %30.2f' % (w, -18 + db(2500 * td), 4 + db(500 * td)))

    print('\nTable 5 - apparent dot length (multiple of Td) after a filter of '
          'full -3 dB width B, fixed threshold theta = 0.5 of nominal key-down '
          'amplitude, signal amplitude scaled by g; [n] = number of separate '
          'marks if > 1; pk = peak/nominal. No noise. Gaussian = no ringing; '
          'brick = ideal brick-wall (Gibbs ringing).')
    gains = [0.6, 0.8, 1.0, 2.0, 4.0]
    print(' shape  B(Hz)  WPM  10-90%rise(ms)  pk(g=1) ' +
          ''.join('   g=%-4.1f' % g for g in gains))
    for shape in ('gauss', 'brick'):
        for bw in (50, 100, 250, 500):
            for w in (5, 20, 40):
                td = 1.2 / w
                rise = 0.679 / bw * 1e3 if shape == 'gauss' else 0.44 / (bw / 2) * 1e3
                out = []
                pk1 = None
                for g in gains:
                    L, n, pk = mark_stats(td, bw, shape, 0.5, g)
                    if g == 1.0:
                        pk1 = pk
                    out.append(('%6.2f' % L) + ('[%d]' % n if n > 1 else '   '))
                print('%6s %6d %4d %15.1f %8.2f  ' % (shape, bw, w, rise, pk1) +
                      ' '.join(out))

    print('\nTable 6 - Rayleigh fading time scales (theoretical)')
    print(' case                         sigma_D(Hz)  fades/s<-10dB  AFD-10dB(ms)'
          '  fades/s<-20dB  AFD-20dB(ms)  Tc(ms)')

    def fade_row(label, sig):
        beta = (2 * math.pi * sig) ** 2
        out = []
        for rdb in (-10, -20):
            rho = 10 ** (rdb / 20.0)
            n = math.sqrt(beta / math.pi) * rho * math.exp(-rho * rho)
            afd = (math.exp(rho * rho) - 1) / n
            out += [n, afd * 1e3]
        return out

    for s in (0.1, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0):
        sig = s / 2.0
        r = fade_row('', sig)
        tc = 0.375 / s * 1e3  # Gaussian spectrum, field correlation 0.5
        print(' HF Gaussian 2sigma=%5.1f Hz   %10.3f  %13.3f  %12.0f  %13.3f  %12.1f  %6.0f'
              % (s, sig, r[0], r[1], r[2], r[3], tc))
    for f in (146e6, 440e6):
        lam = 3e8 / f
        for v in (1.5, 15.0, 30.0):
            fm = v / lam
            sig = fm / math.sqrt(2)
            r = fade_row('', sig)
            tc = 9.0 / (16 * math.pi * fm) * 1e3
            print(' mobile %3.0f MHz v=%4.1f m/s fm=%5.1f %6.2f  %13.3f  %12.1f  %13.3f  %12.2f  %6.1f'
                  % (f / 1e6, v, fm, sig, r[0], r[1], r[2], r[3], tc))
    print(' (Tc HF: field correlation 0.5 for a Gaussian spectrum, 0.375/S; '
          'mobile: 9/(16 pi fm) rule of thumb)')

    print('\nTable 7 - LEO satellite Doppler, zenith pass (theoretical)')
    mu = 3.986004418e14
    re = 6371e3
    c = 299792458.0
    print(' h(km)  f(MHz)   max shift at 0 deg elev (Hz)   max rate at TCA (Hz/s)'
          '   drift over 0.6 s char / 3 s word at TCA (Hz)')
    for h in (400e3, 800e3):
        r = re + h
        v = math.sqrt(mu / r)
        # range-rate at horizon: v * cos(angle between velocity and LOS)
        # geometry: angle at Earth centre where elevation = 0: cos(phi) = re/r
        phi = math.acos(re / r)
        # satellite position (r sin phi, r cos phi), observer (0, re)
        sx, sy = r * math.sin(phi), r * math.cos(phi)
        lx, ly = sx - 0.0, sy - re
        ll = math.hypot(lx, ly)
        vx, vy = -v * math.cos(phi), v * math.sin(phi)  # moving toward observer
        rr = (vx * lx + vy * ly) / ll
        # range acceleration at TCA (zenith): r*re*omega^2/h = v^2*re/(r*h)
        rate_acc = (v * v) / h * (re / r)
        for f in (29.45e6, 145.9e6, 435.0e6, 2400e6):
            shift = abs(rr) * f / c
            rate = rate_acc * f / c
            print(' %5.0f %7.2f   %26.0f   %22.1f   %20.1f / %.0f'
                  % (h / 1e3, f / 1e6, shift, rate, rate * 0.6, rate * 3.0))

    print('\nTable 8 - long-path minus short-path delay (theoretical, '
          'round-the-world group delay taken as 138 ms)')
    rtw = 0.138
    print(' SP distance (km)   LP-SP delay (ms)   in dots at 20 WPM   at 40 WPM')
    for d in (2000, 5000, 8000, 10000, 15000, 19000):
        dl = rtw * (1 - 2 * d / 40030.0)
        print(' %16d   %16.1f   %17.2f   %9.2f' % (d, dl * 1e3, dl / 0.060, dl / 0.030))


if __name__ == '__main__':
    main()
