#!/usr/bin/env python3
"""Derived numbers for review-propagation-fading-scintillation.md.

Standard library only; run as:  python3 -I review-propagation-fading-scintillation-derived.py

Everything printed here is [derived] from the stated inputs. The models are
deliberately simple and are theoretical planning aids, not measurements:

  * spherical Earth, circular polar orbit, Earth rotation ignored;
  * the pass is in the station's magnetic meridian plane (overhead pass);
  * centred, axis-aligned dipole field, B0 = 31.2 uT at the surface equator;
  * ionosphere = thin shell at 350 km holding ALL of the stated vertical TEC
    (an upper bound for satellites below ~1000 km, which sit inside the
    topside and see only part of the column);
  * Faraday rotation from Rec. ITU-R P.531-16 eq. (4):
        theta[rad] = 2.36e-14 * B_L[T] * N_T[el/m2] / f[GHz]^2
  * ionospheric phase advance from Rec. ITU-R P.531-16 eq. (6):
        t[s] = 1.345e-7 * N_T / f[Hz]^2   ->   Doppler = 1.345e-7/f * dN_T/dt
  * Fresnel scale as used by Crane (1974): sqrt(lambda * z_eff),
        z_eff = z1*z2/(z1+z2), z1 = receiver-to-shell, z2 = shell-to-satellite
    and the corner ("Fresnel") frequency = v_perp / sqrt(lambda * z_eff).
"""
import math

RE = 6371.0            # km
MU = 398600.4418       # km^3/s^2
C = 299792.458         # km/s
H_ION = 350.0          # km, thin-shell height
B0 = 31.2e-6           # T, dipole equatorial surface field

FREQS_MHZ = [29.5, 145.9, 435.6, 1269.0, 2400.0, 10450.0]


def lam_km(f_mhz):
    return C / (f_mhz * 1e6)


def dipole_B(pos):
    """Centred axial dipole. pos = (x, z) in the meridian plane, km. Returns (Bx, Bz) in T.
    z is the dipole/rotation axis (north). Field points north at the equator, down at the north pole."""
    x, z = pos
    r = math.hypot(x, z)
    lat = math.atan2(z, x)
    k = B0 * (RE / r) ** 3
    b_r = -2.0 * k * math.sin(lat)      # radial (outward positive)
    b_n = k * math.cos(lat)             # northward (increasing latitude)
    # unit vectors
    er = (math.cos(lat), math.sin(lat))
    en = (-math.sin(lat), math.cos(lat))
    return (b_r * er[0] + b_n * en[0], b_r * er[1] + b_n * en[1])


def pass_samples(h_sat, mag_lat_deg, dt=0.25):
    """Overhead pass in the magnetic meridian plane, satellite moving south to north.
    Yields dict per time step while elevation > 0."""
    rs = RE + h_sat
    w = math.sqrt(MU / rs ** 3)                 # rad/s
    lat0 = math.radians(mag_lat_deg)
    stn = (RE * math.cos(lat0), RE * math.sin(lat0))
    up = (math.cos(lat0), math.sin(lat0))
    north = (-math.sin(lat0), math.cos(lat0))
    # horizon half-angle
    psi_max = math.acos(RE / rs)
    n = int(2 * psi_max / (w * dt)) + 1
    out = []
    for i in range(n + 1):
        t = i * dt
        psi = -psi_max + w * t                  # satellite latitude offset from station
        lat = lat0 + psi
        sat = (rs * math.cos(lat), rs * math.sin(lat))
        los = (sat[0] - stn[0], sat[1] - stn[1])
        rng = math.hypot(*los)
        u = (los[0] / rng, los[1] / rng)        # unit vector station -> satellite
        sin_el = u[0] * up[0] + u[1] * up[1]
        if sin_el <= 0:
            continue
        el = math.asin(sin_el)
        # shell intersection distance z1 from station along LOS
        b = RE * sin_el
        z1 = -b + math.sqrt(b * b + 2 * RE * H_ION + H_ION ** 2)
        if z1 >= rng:                           # satellite below shell (not for our cases)
            continue
        ipp = (stn[0] + u[0] * z1, stn[1] + u[1] * z1)
        r_ipp = math.hypot(*ipp)
        # zenith angle at the pierce point
        cos_chi = (ipp[0] * u[0] + ipp[1] * u[1]) / r_ipp
        obliq = 1.0 / cos_chi
        Bx, Bz = dipole_B(ipp)
        # propagation direction for the downlink is satellite -> station = -u
        b_long = -(Bx * u[0] + Bz * u[1])
        side = 'S' if psi < 0 else 'N'
        out.append(dict(t=t, el=math.degrees(el), rng=rng, z1=z1, z2=rng - z1, ipp=ipp,
                        u=u, obliq=obliq, b_long=b_long, side=side,
                        az_north=(u[0] * north[0] + u[1] * north[1]) > 0))
    # derivatives
    for i in range(1, len(out) - 1):
        a, c_ = out[i - 1], out[i + 1]
        d = c_['t'] - a['t']
        vx = (c_['ipp'][0] - a['ipp'][0]) / d
        vz = (c_['ipp'][1] - a['ipp'][1]) / d
        u = out[i]['u']
        v_par = vx * u[0] + vz * u[1]
        out[i]['v_ipp'] = math.hypot(vx, vz)
        out[i]['v_perp'] = math.sqrt(max(0.0, vx * vx + vz * vz - v_par * v_par))
        out[i]['el_rate'] = (c_['el'] - a['el']) / d
        out[i]['d_obliq'] = (c_['obliq'] - a['obliq']) / d
        out[i]['d_fr_geom'] = (c_['obliq'] * c_['b_long'] - a['obliq'] * a['b_long']) / d
        out[i]['range_rate'] = (c_['rng'] - a['rng']) / d
    return out[1:-1]


def nearest(samples, el, side):
    best = None
    for s in samples:
        if s['side'] != side:
            continue
        if best is None or abs(s['el'] - el) < abs(best['el'] - el):
            best = s
    return best


def section(title):
    print()
    print('=' * 100)
    print(title)
    print('=' * 100)


# ---------------------------------------------------------------------------------------------
section('1. Free-space path loss relative to zenith, and time above elevation (overhead pass)')
print('h_sat  period  v_orb   pass>0deg  pass>10deg | extra FSPL vs zenith at el = 0, 5, 10, 20, 30, 45 deg')
for h in (420, 500, 800, 1000, 1340, 1450):
    rs = RE + h
    v = math.sqrt(MU / rs)
    per = 2 * math.pi * math.sqrt(rs ** 3 / MU) / 60
    s = pass_samples(h, 50.0, dt=0.5)
    t_all = s[-1]['t'] - s[0]['t']
    s10 = [x for x in s if x['el'] >= 10]
    t10 = s10[-1]['t'] - s10[0]['t']
    row = []
    for el in (0, 5, 10, 20, 30, 45):
        e = math.radians(el)
        b = RE * math.sin(e)
        rng = -b + math.sqrt(b * b + 2 * RE * h + h * h)
        row.append(20 * math.log10(rng / h))
    print(f'{h:5d}  {per:5.1f}m  {v:5.2f}  {t_all/60:6.1f} min  {t10/60:6.1f} min |' +
          ''.join(f' {x:5.1f}' for x in row) + ' dB')

# ---------------------------------------------------------------------------------------------
section('2. Pierce-point scan speed, Fresnel scale and corner frequency (thin shell 350 km)')
print('Check against Crane (1974): 1000 km satellite, el 18 deg, shell 300 km in his case:')
print('  he quotes ray speed ~1.0 km/s perpendicular to the line of sight, Fresnel zone 0.7 km')
print('  (400 MHz) and 1.1 km (150 MHz), spectra flattening at 1.5 Hz and 0.9 Hz.')
print()
print('h_sat  el  side | v_ipp  v_perp  z1    z2    z_eff | f_MHz: Fresnel sqrt(lam*z) [m] / corner freq v_perp/sqrt(lam*z) [Hz]')
for h in (500, 800, 1000, 1340, 1450):
    s = pass_samples(h, 50.0)
    for el in (10, 20, 45, 85):
        x = nearest(s, el, 'S')
        zeff = x['z1'] * x['z2'] / (x['z1'] + x['z2'])
        cells = []
        for f in FREQS_MHZ:
            fr = math.sqrt(lam_km(f) * zeff)            # km
            cells.append(f'{f:g}: {fr*1000:5.0f} m / {x["v_perp"]/fr:5.2f} Hz')
        print(f'{h:5d} {el:3d}  {x["side"]}   | {x["v_ipp"]:5.2f}  {x["v_perp"]:5.2f}  {x["z1"]:5.0f} {x["z2"]:5.0f} {zeff:5.0f} | ' +
              ' ; '.join(cells))
    print()
print('Side pass at closest approach (satellite velocity entirely across the line of sight):')
print('  v_perp = v_orb * z1 / range (similar triangles, apex at the receiver)')
print('h_sat  max el | v_perp  z_eff | corner freq [Hz] at 29.5 / 145.9 / 435.6 / 1269 / 2400 / 10450 MHz')
for h in (500, 800, 1000, 1340, 1450):
    v_orb = math.sqrt(MU / (RE + h))
    for el in (10, 20, 45):
        e = math.radians(el)
        b = RE * math.sin(e)
        z1 = -b + math.sqrt(b * b + 2 * RE * H_ION + H_ION ** 2)
        rng = -b + math.sqrt(b * b + 2 * RE * h + h * h)
        vp = v_orb * z1 / rng
        zeff = z1 * (rng - z1) / rng
        row = [vp / math.sqrt(lam_km(f) * zeff) for f in FREQS_MHZ]
        print(f'{h:5d}  {el:5d}  | {vp:5.2f}  {zeff:5.0f} | ' + ' / '.join(f'{x:5.2f}' for x in row))
print()
print('Note: v_perp is the full geometric scan speed across the line of sight. Field-aligned')
print('irregularities scanned along the field (meridian passes at low magnetic latitude) give a')
print('much lower EFFECTIVE velocity; Rogers et al. (2009) found v_eff 200-1630 m/s, mean 730 m/s,')
print('for a 767 km satellite over Kwajalein. Scale the corner frequencies by v_eff/v_perp.')

# ---------------------------------------------------------------------------------------------
section('3. Faraday rotation: total turns, polarisation nulls per pass, fastest null period')
print('theta = 2.36e-14 * B_L * N_T / f_GHz^2 (P.531-16 eq. 4). Slant N_T = vTEC * obliquity (thin shell).')
print('Nulls counted as sum(|d theta|)/pi while elevation > 5 deg (linear antenna at both ends, no spin).')
print()
for mag_lat, label in ((50.0, 'mid-latitude, magnetic latitude 50 N'),
                       (65.0, 'auroral, magnetic latitude 65 N'),
                       (15.0, 'low latitude / anomaly crest, magnetic latitude 15 N')):
    print(f'--- station: {label}; satellite 1340 km (RS-44-like) and 800 km ---')
    for h in (1340, 800):
        s = [x for x in pass_samples(h, mag_lat) if x['el'] >= 5.0]
        geom = [x['obliq'] * x['b_long'] for x in s]         # T, slant-weighted longitudinal field
        g_zen = max(s, key=lambda x: x['el'])
        acc = sum(abs(geom[i + 1] - geom[i]) for i in range(len(geom) - 1))
        max_rate = max(abs(x['d_fr_geom']) for x in s)       # T/s
        print(f' h={h} km: obliquity*B_L ranges {min(geom)*1e6:6.1f} .. {max(geom)*1e6:6.1f} uT; '
              f'at max elevation {g_zen["obliq"]*g_zen["b_long"]*1e6:6.1f} uT; pass>5deg {((s[-1]["t"]-s[0]["t"])/60):.1f} min')
        print('   vTEC   f_MHz | turns at max el | max turns in pass | nulls in pass | shortest null spacing')
        for vtec in (5, 20, 50, 100):
            n_t = vtec * 1e16
            for f in (29.5, 145.9, 435.6, 1269.0):
                k = 2.36e-14 * n_t / (f / 1000.0) ** 2            # rad per tesla
                turns_zen = abs(k * g_zen['obliq'] * g_zen['b_long']) / (2 * math.pi)
                turns_max = max(abs(k * g) for g in geom) / (2 * math.pi)
                nulls = k * acc / math.pi
                rate = k * max_rate                                # rad/s
                spacing = math.pi / rate if rate > 0 else float('inf')
                sp = f'{spacing:8.1f} s' if spacing < 5000 else '   >5000 s'
                print(f'   {vtec:4d}  {f:6.1f} | {turns_zen:10.2f}      | {turns_max:10.2f}        | {nulls:8.1f}      | {sp}')
    print()

# ---------------------------------------------------------------------------------------------
section('4. Ionospheric (dispersive) Doppler from the changing slant TEC of a smooth ionosphere')
print('Doppler = 1.345e-7 / f * d(N_slant)/dt ; smooth thin shell, overhead pass. Peak value in pass (el > 5 deg).')
print('h_sat  vTEC | peak d(obliq)/dt [1/s] | peak ionospheric Doppler [Hz] at 29.5 / 145.9 / 435.6 / 1269 / 2400 MHz')
for h in (500, 800, 1340):
    s = [x for x in pass_samples(h, 50.0) if x['el'] >= 5.0]
    pk = max(abs(x['d_obliq']) for x in s)
    for vtec in (5, 20, 50, 100):
        row = [1.345e-7 / (f * 1e6) * vtec * 1e16 * pk for f in (29.5, 145.9, 435.6, 1269.0, 2400.0)]
        print(f'{h:5d}  {vtec:4d} | {pk:10.5f}             | ' + ' / '.join(f'{x:7.3f}' for x in row))
print()
print('Structured ionosphere (illustrative): a TEC gradient of dN [TECU] crossed in dt [s] gives')
for dn, dt in ((1, 10), (10, 60), (10, 10), (20, 5)):
    row = [1.345e-7 / (f * 1e6) * dn * 1e16 / dt for f in (145.9, 435.6)]
    print(f'  {dn:3d} TECU in {dt:3d} s -> {row[0]:6.2f} Hz at 145.9 MHz, {row[1]:6.2f} Hz at 435.6 MHz')

# ---------------------------------------------------------------------------------------------
section('5. Scintillation scaling helpers')
print('S4 scaling f^-1.5 (weak/moderate only, P.531-16 5.1); sigma_phi scaling 1/f.')
for f1, f2 in ((137.67, 145.9), (150.0, 145.9), (250.0, 145.9), (250.0, 435.6), (413.0, 435.6), (400.0, 435.6),
               (145.9, 435.6), (145.9, 29.5), (435.6, 1269.0), (435.6, 2400.0), (435.6, 10450.0)):
    print(f'  {f1:7.2f} -> {f2:8.1f} MHz : S4 x {(f1/f2)**1.5:7.3f} ; sigma_phi x {(f1/f2):6.3f} ; Fresnel corner freq x {(f2/f1)**0.5:5.2f}')
print()
print('P.531-16 eq. (8): Pfluc = 27.5 * S4^1.26 dB (0 <= S4 <= 1)')
for s4 in (0.1, 0.2, 0.3, 0.5, 0.6, 0.8, 1.0):
    print(f'  S4 = {s4:3.1f} -> peak-to-peak {27.5 * s4 ** 1.26:5.1f} dB')


def gammainc_lower_reg(a, x):
    """Regularised lower incomplete gamma P(a, x) by series (adequate for a <= ~120)."""
    if x <= 0:
        return 0.0
    term = 1.0 / a
    total = term
    n = 1
    while abs(term) > 1e-15 * abs(total) and n < 100000:
        term *= x / (a + n)
        total += term
        n += 1
    return total * math.exp(-x + a * math.log(x) - math.lgamma(a))


print()
print('Nakagami-m intensity with m = 1/S4^2: fraction of time the signal is more than X dB below its mean')
print('  S4    m      X=3 dB     6 dB      10 dB     15 dB     20 dB')
for s4 in (0.2, 0.3, 0.5, 0.6, 0.8, 1.0):
    m = 1.0 / s4 ** 2
    row = [gammainc_lower_reg(m, m * 10 ** (-x / 10)) for x in (3, 6, 10, 15, 20)]
    print(f'  {s4:3.1f} {m:6.2f}  ' + '  '.join(f'{p*100:8.4f}%' for p in row))

print()
print('Mid-latitude fade depths, P.618-14 Table 2 (0.1 and 0.2 GHz columns scale as ~f^-2):')
for pct, a100, a200, a500 in ((1, 5.9, 1.5, 0.2), (0.5, 9.3, 2.3, 0.4), (0.2, 16.6, 4.2, 0.7), (0.1, 25.0, 6.2, 1.0)):
    n = math.log(a100 / a200) / math.log(2.0)
    a146 = a100 * (100.0 / 145.9) ** n
    n2 = math.log(a200 / a500) / math.log(2.5)
    a436 = a200 * (200.0 / 435.6) ** n2
    print(f'  {pct:4}% of time: 100 MHz {a100:5.1f} dB, 200 MHz {a200:4.1f} dB, 500 MHz {a500:3.1f} dB ; '
          f'log-log interpolation -> 145.9 MHz {a146:5.1f} dB (exponent {n:4.2f}), 435.6 MHz {a436:4.2f} dB (exponent {n2:4.2f})')

# ---------------------------------------------------------------------------------------------
section('6. Two-ray ground reflection (flat ground, reflection coefficient -1): lobes and fade period')
print('Nulls where 2*h*sin(el) = n*lambda. Lobes horizon->zenith = 2h/lambda. Fade period from the elevation')
print('rate of an 800 km and a 1340 km overhead pass (side passes change elevation more slowly, so their')
print('fade periods are longer).')
for h_sat in (800, 1340):
    s = pass_samples(h_sat, 50.0)
    print(f'--- satellite {h_sat} km, overhead pass: elevation rate deg/s at el 5/10/20/45: ' +
          ', '.join(f'{nearest(s, e, "S")["el_rate"]:.3f}' for e in (5, 10, 20, 45)))
    print(' ant h [m]  f_MHz | lobes | first null el | null spacing at el=10 deg | fade period at el 10 (overhead) | at el 30')
    for h_ant in (2.0, 5.0, 10.0, 20.0):
        for f in (29.5, 145.9, 435.6):
            lam = lam_km(f) * 1000.0
            lobes = 2 * h_ant / lam
            first = math.degrees(math.asin(min(1.0, lam / (2 * h_ant)))) if lam / (2 * h_ant) <= 1 else float('nan')
            d_el10 = math.degrees(lam / (2 * h_ant * math.cos(math.radians(10))))
            d_el30 = math.degrees(lam / (2 * h_ant * math.cos(math.radians(30))))
            r10 = nearest(s, 10, 'S')['el_rate']
            r30 = nearest(s, 30, 'S')['el_rate']
            print(f'   {h_ant:5.1f}   {f:6.1f} | {lobes:5.1f} | {first:8.1f} deg  | {d_el10:8.2f} deg              | '
                  f'{d_el10/r10:8.1f} s                      | {d_el30/r30:6.1f} s')

# ---------------------------------------------------------------------------------------------
section('7. Spin/tumble: amplitude-fade period and frequency modulation of a rotating antenna')
print('Peak Doppler of a phase centre at radius r from the spin axis: f_d = 2*pi*r*f_rot/lambda (axis perpendicular')
print('to the line of sight). Circular-polarisation phase wind-up adds +/- f_rot for rotation about the line of sight.')
print(' case                         period [s]  f_rot [Hz]  r [m] | f_d at 145.9 | f_d at 435.6 | fades at 2x rate: period [s]')
for name, period, r in (('AO-7 Z spin (20.1 min, 2023)', 1206.0, 0.3),
                        ('AO-7 Z spin (16 min average)', 960.0, 0.3),
                        ('AO-7 at launch (3 min)', 180.0, 0.3),
                        ('FO-29 (16.3 s, 1999)', 16.3, 0.3),
                        ('FO-29 (10.7 s, 1999)', 10.7, 0.3),
                        ('LUME-1 (1 rpm)', 60.0, 0.15),
                        ('AO-73 (5 s tumble, 2022)', 5.0, 0.15),
                        ('AO-73 (2 s, ~30 rpm, 2023)', 2.0, 0.15),
                        ('RS-44 + stage, assumed 60 s', 60.0, 2.0),
                        ('RS-44 + stage, assumed 10 s', 10.0, 2.0)):
    frot = 1.0 / period
    fd = [2 * math.pi * r * frot / (lam_km(f) * 1000.0) for f in (145.9, 435.6)]
    print(f' {name:28s} {period:9.1f}  {frot:9.4f}  {r:5.2f} | {fd[0]:8.3f} Hz  | {fd[1]:8.3f} Hz  | {period/2:8.1f}')
print(' (The RS-44 rows are illustrative assumptions: no measured tumble period was found.)')

# ---------------------------------------------------------------------------------------------
section('8. External noise: Fam = c - d*log10(f_MHz), dB above kT0b, and equivalent temperature')
print('Constants as quoted in NTIA TR-02-390 for the ITU-R P.372 model (below 200 MHz) and Hagn (above 200 MHz).')
models = {
    'ITU business    (<200 MHz)': (76.8, 27.7),
    'ITU residential (<200 MHz)': (72.5, 27.7),
    'ITU rural       (<200 MHz)': (67.2, 27.7),
    'Galactic (c=52, d=23; reproduces NTIA Table 1)': (52.0, 23.0),
    'Hagn business    (>200 MHz)': (49.2, 15.8),
    'Hagn residential (>200 MHz)': (45.2, 15.8),
    'Hagn rural       (>200 MHz)': (39.3, 15.8),
}
print(' model                                          |   29.5 MHz        |  145.9 MHz        |  435.6 MHz')
for name, (c_, d_) in models.items():
    cells = []
    for f in (29.5, 145.9, 435.6):
        ok = (('<200' in name and f < 200) or ('>200' in name and f > 200) or 'Galactic' in name)
        if not ok:
            cells.append('      n/a        ')
            continue
        fa = c_ - d_ * math.log10(f)
        t = 290.0 * 10 ** (fa / 10)
        cells.append(f'{fa:5.1f} dB {t:8.0f} K')
    print(f' {name:46s} | ' + ' | '.join(cells))
print(' check, NTIA TR-02-390 Table 1 at 137.5 MHz: business 17.6, residential 13.2, rural 8.0, galactic 2.8 dB:')
print('  ' + ', '.join(f'{c_ - d_*math.log10(137.5):.1f}' for c_, d_ in ((76.8, 27.7), (72.5, 27.7), (67.2, 27.7), (52.0, 23.0))))
print(' check at 402.5 MHz (Hagn): business 8.1, residential 4.1, rural -1.9, galactic -7.9 dB:')
print('  ' + ', '.join(f'{c_ - d_*math.log10(402.5):.1f}' for c_, d_ in ((49.2, 15.8), (45.2, 15.8), (39.3, 15.8), (52.0, 23.0))))
print()
print('Noise power in a 2.5 kHz SSB bandwidth and in a 6.25 Hz tone bin, for total system Fa+NF (dB over kT0b):')
for f_db in (2, 5, 10, 13, 17):
    p_ssb = -174 + f_db + 10 * math.log10(2500)
    p_bin = -174 + f_db + 10 * math.log10(6.25)
    print(f'  F = {f_db:2d} dB : {p_ssb:7.1f} dBm in 2.5 kHz ; {p_bin:7.1f} dBm in 6.25 Hz')

# ---------------------------------------------------------------------------------------------
section('9. Doppler spread <-> coherence time conversions used in the review')
print('Mokole (1991): Gaussian autocorrelation exp(-(tau/tau0)^2) -> one-sigma spectral width 1/(pi*tau0*sqrt(2)).')
for tau0 in (0.024, 0.05, 0.1, 0.256, 0.5, 1.0, 2.0, 4.5):
    print(f'  tau0 = {tau0*1000:6.0f} ms -> sigma_f = {1/(math.pi*tau0*math.sqrt(2)):6.2f} Hz')
print('Rogers et al. (2009): CT = 1/Doppler spread (central 68.3 % of power), two-way radar path:')
for s4 in (0.2, 0.5, 1.0, 1.5, 2.2):
    ct158 = 1.46 * math.exp(-1.40 * s4)
    ct422 = 2.31 * math.exp(-1.10 * s4)
    print(f'  two-way S4(422 MHz) = {s4:3.1f}: CT(158 MHz) = {ct158:5.2f} s (spread {1/ct158:5.2f} Hz), '
          f'CT(422 MHz) = {ct422:5.2f} s (spread {1/ct422:5.2f} Hz)')
print()
print('Planning rule in the brief: tone spacing >= 2 x Doppler width. Largest tolerable width per spacing:')
for sp in (6.25, 15.625, 31.25, 62.5, 125.0):
    print(f'  spacing {sp:7.3f} Hz -> Doppler width <= {sp/2:6.2f} Hz ; tone of 1/spacing = {1000/sp:6.1f} ms')

# ---------------------------------------------------------------------------------------------
section('10. Fixed terminal, off-path scatterer: fringe (fade) rate as the satellite direction changes')
print('A scatterer at horizontal distance D adds a path that differs by about D*(1-cos(angle)); as the satellite')
print('direction turns at w rad/s the fringe rate is at most D*w/lambda (scatterer broadside to the motion).')
print('w = 0.00175 rad/s (0.1 deg/s, low elevation) and 0.0093 rad/s (v/h for 800 km at zenith).')
print('  D [m] | 145.9 MHz: low el / zenith [Hz] | 435.6 MHz: low el / zenith [Hz]')
for d_m in (3.0, 10.0, 30.0, 100.0, 300.0, 1000.0):
    row = []
    for f in (145.9, 435.6):
        lam = lam_km(f) * 1000.0
        row.append(f'{d_m*0.00175/lam:7.3f} / {d_m*0.0093/lam:7.3f}')
    print(f' {d_m:6.0f} | {row[0]}               | {row[1]}')

# ---------------------------------------------------------------------------------------------
section('11. Where the line of sight pierces the 350 km shell: ground distance from the station')
print(' elevation | great-circle angle | ground distance')
for el in (0, 5, 10, 20, 30, 45, 60):
    e = math.radians(el)
    psi = math.pi / 2 - e - math.asin(RE * math.cos(e) / (RE + H_ION))
    print(f'   {el:3d} deg |   {math.degrees(psi):5.1f} deg        | {psi*RE:6.0f} km')

# ---------------------------------------------------------------------------------------------
section('12. Auroral absorption, P.531-16 Table 2 (127 MHz), scaled by 1/f^2 as P.531-16 Table 3 states')
print(' % time | 127 MHz el 20 / el 5 | 145.9 MHz el 20 / el 5 | 435.6 MHz el 20 / el 5 | 29.5 MHz el 20 / el 5 (formal scaling only)')
for pct, a20, a5 in ((0.1, 1.5, 2.9), (1, 0.9, 1.7), (2, 0.7, 1.4), (5, 0.6, 1.1), (50, 0.2, 0.4)):
    cells = []
    for f in (145.9, 435.6, 29.5):
        k = (127.0 / f) ** 2
        cells.append(f'{a20*k:6.2f} / {a5*k:6.2f} dB')
    print(f'  {pct:4} | {a20:4.1f} / {a5:4.1f} dB        | ' + ' | '.join(cells))

# ---------------------------------------------------------------------------------------------
section('13. Rms Doppler width implied by Crane (1974) fade durations, assuming Rayleigh fading')
print('Rice level-crossing theory for a Rayleigh envelope with rms Doppler sigma (Hz):')
print('  mean fade duration below rho (amplitude / rms amplitude) = (exp(rho^2) - 1) / (2*sqrt(pi)*sigma*rho)')
print('Crane thresholds are relative to the MEAN LOG power, which for Rayleigh lies 2.51 dB below the mean power')
print('(Euler constant: 10*log10(e)*0.5772). His records were sampled at 15 Hz (66.7 ms), so durations of')
print('50-80 ms are at the sampling resolution: the widths below are LOWER BOUNDS.')
offs = 10 * math.log10(math.e) * 0.5772156649
for label, thr_db, dur in (('150 MHz, -3 dB threshold, mean fade duration 0.05 s', -3.0, 0.05),
                           ('400 MHz, -3 dB threshold, mean fade duration 0.08 s', -3.0, 0.08),
                           ('150 MHz, 0 dB threshold, fade rate 9.2 Hz', 0.0, 1 / 9.2),
                           ('400 MHz, 0 dB threshold, fade rate 7.2 Hz', 0.0, 1 / 7.2),
                           ('150 MHz quiet (noise-affected), fade rate 6.2 Hz', 0.0, 1 / 6.2),
                           ('400 MHz quiet (noise-affected), fade rate 3.8 Hz', 0.0, 1 / 3.8)):
    rho2 = 10 ** ((thr_db - offs) / 10)
    rho = math.sqrt(rho2)
    sigma = (math.exp(rho2) - 1) / (2 * math.sqrt(math.pi) * rho * dur)
    print(f'  {label:52s}: rho^2 = {rho2:5.3f} -> sigma >= {sigma:4.1f} Hz (full 2-sigma width {2*sigma:4.1f} Hz)')

# ---------------------------------------------------------------------------------------------
section('14. Small conversions quoted in the review')
print('(a) Complex decorrelation time implied by the section-13 rms Doppler bounds, tau0 = 1/(pi*sqrt(2)*sigma):')
for sg in (2.0, 2.2, 2.6, 3.5):
    print(f'    sigma = {sg:3.1f} Hz -> tau0 = {1000/(math.pi*math.sqrt(2)*sg):5.0f} ms')
print('(b) P.618-14 Table 1 Faraday rotation (slant TEC 1e18 el/m^2, about 30 deg elevation), scaled by f^-2:')
for f in (29.5, 145.9, 435.6, 1269.0, 2400.0, 10450.0):
    print(f'    {f:8.1f} MHz: {30.0*(100.0/f)**2:9.3f} rotations ({30.0*(100.0/f)**2*360:10.1f} deg)')
print('(c) Pseudo-Brewster elevation, arctan(1/sqrt(eps_r)), lossless-dielectric approximation:')
for eps in (4, 13, 30, 80):
    print(f'    eps_r = {eps:3d} -> {math.degrees(math.atan(1/math.sqrt(eps))):5.1f} deg')
print('(d) Log-frequency interpolation of the measured NTIA TR-11-478 Fam (112.5 and 221.5 MHz) to 145.9 MHz:')
for label, a, b in (('residential (with nearby businesses)', 17.8, 8.9), ('business (downtown)', 28.1, 15.5)):
    slope = (b - a) / math.log10(221.5 / 112.5)
    v = a + slope * math.log10(145.9 / 112.5)
    t = 290.0 * 10 ** (v / 10)
    print(f'    {label:38s}: {v:5.1f} dB ({t:8.0f} K); slope {slope:6.1f} dB/decade')
print('(e) A linear antenna rotating at f_rot about the line of sight, received on a circular antenna, is shifted')
print('    by +/- f_rot; received on a linear antenna it is amplitude-modulated at 2*f_rot (sidebands at +/- f_rot):')
for label, period in (('AO-7, 20.1 min', 1206.0), ('FO-29, 16.3 s (1999)', 16.3), ('FO-29, 10.7 s (1999)', 10.7),
                      ('AO-73, 5 s', 5.0), ('AO-73, 2 s (about 30 rpm)', 2.0), ('LUME-1, 1 rpm', 60.0)):
    print(f'    {label:26s}: f_rot = {1/period:7.4f} Hz ; linear-linear nulls every {period/2:7.1f} s')
print('(f) Faraday rotation as a frequency shift on a circular antenna = (rotation rate)/(2*pi) = 1/(2*null spacing):')
for sp in (25.0, 51.0, 127.0, 506.0):
    print(f'    null spacing {sp:6.0f} s -> {1/(2*sp):7.4f} Hz')
print('(g) Noise power kT0B*F: -174 dBm/Hz + 10log10(B) + F')
for F in (3.6, 7.3, 12.6, 14.4, 16.9, 23.3):
    print(f'    Fa = {F:4.1f} dB -> {-174+10*math.log10(2500)+F:7.1f} dBm in 2.5 kHz ; {-174+10*math.log10(6.25)+F:7.1f} dBm in 6.25 Hz')
print('(h) Speed of the diffraction pattern over the ground for a satellite overhead: v_orb * z1/(h - z1), thin screen')
print('    at z1 = 350 km; time for a pattern feature of size L to pass a fixed antenna = L / speed:')
for h in (767, 1000, 1030, 1340):
    v_orb = math.sqrt(MU / (RE + h))
    vp = v_orb * H_ION / (h - H_ION)
    print(f'    h = {h:4d} km: pattern speed {vp:5.2f} km/s ; 100 m -> {100/vp:5.0f} ms ; 300 m -> {300/vp:5.0f} ms ; 10 km -> {10/vp:5.2f} s')
print('(i) Net smooth-ionosphere Doppler for a loop-back through an inverting 145.9-up / 435.6-down transponder with')
print('    both legs on the same path: -d_up + d_down, with d proportional to 1/f (section 4 values for 1340 km):')
for vtec, d_up, d_dn in ((5, 0.24, 0.08), (20, 0.96, 0.32), (50, 2.40, 0.80), (100, 4.79, 1.61)):
    print(f'    vTEC {vtec:3d}: uplink {d_up:4.2f} Hz, downlink {d_dn:4.2f} Hz -> net magnitude {abs(-d_up + d_dn):4.2f} Hz ; '
          f'error if a beacon-measured downlink term is scaled by f_up/f_down: {abs(d_up - d_dn*145.9/435.6):4.2f} Hz')
print('(j) Vegetation, Rec. ITU-R P.833-10: maximum excess attenuation Am = 1.37 * f_MHz^0.42 (mixed forest, terrestrial')
print('    paths, St Petersburg) and slant-path fit L = 0.25 * f_MHz^0.39 * d^0.25 * theta^0.05 (pine, Austria;')
print('    frequency range of that fit is not stated in the Recommendation):')
for f in (145.9, 435.6):
    am = 1.37 * f ** 0.42
    cells = []
    for d_m, th in ((10, 10), (20, 20), (50, 10), (50, 30)):
        cells.append(f'd={d_m} m, el={th} deg: {0.25 * f ** 0.39 * d_m ** 0.25 * th ** 0.05:4.1f} dB')
    print(f'    {f:6.1f} MHz: Am = {am:4.1f} dB ; slant ' + ' ; '.join(cells))
print('(k) Share of the time above 10 deg elevation that an overhead pass spends below 45 deg (circular orbit,')
print('    time proportional to Earth-central angle):')
for h in (500, 800, 1340, 1450):
    def psi(el_deg, h=h):
        e = math.radians(el_deg)
        return math.pi / 2 - e - math.asin(RE * math.cos(e) / (RE + h))
    print(f'    h = {h:4d} km: {100*(1 - psi(45)/psi(10)):4.1f}% below 45 deg')
print('(l) Loop-back through an inverting 145.9-up / 435.6-down transponder: geometric shift = -(f_down - f_up)*v/c,')
print('    so a frequency bias of 1 Hz reads as a range-rate bias of c/(f_down - f_up):')
df = (435.6 - 145.9) * 1e6
print(f'    1 Hz <-> {C*1000/df:5.2f} m/s ; the net ionospheric terms of (i) read as ' +
      ', '.join(f'{b*C*1000/df:4.2f}' for b in (0.16, 0.64, 1.60, 3.18)) + ' m/s for vTEC 5, 20, 50, 100')
