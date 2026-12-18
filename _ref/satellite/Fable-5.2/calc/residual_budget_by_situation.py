#!/usr/bin/env python3
"""Theoretical calculation, not a measurement: residual frequency error by situation.

What it computes
  A signal sent from station A through an inverting linear transponder and
  received at station B, with BOTH stations correcting their own hop from an
  orbit prediction (the "constant frequency at the satellite" convention). The
  program adds up what is then left at B's receiver, term by term:

    offset (Hz)                               drift (Hz/s)
    -----------                               ------------
    orbit timing error, common to A and B     the same timing errors times the
    A's own timing error (clock, latency,       second derivative of the Doppler
      station position), on the uplink band   translation-oscillator drift
    B's own timing error, on the downlink     reference drift of both radios
    A's radio reference error (uplink band)
    B's radio reference error (downlink band)
    translation-oscillator error of the satellite
    ionospheric Doppler on both hops

  It prints (A) the geometry figures used, (B) how fast a timing error turns
  into offset and into movement inside one word for the modem's four tone
  lengths, (C) the term-by-term budget for a list of situations from moderate
  to worst, and (D) a summary that sets each total beside the receiver search
  ranges the application already declares.

Why the timing terms are written this way
  For an inverting transponder the received frequency is
      f_rx = f_down + (f_up * beta_A - f_down * beta_B) + translation error,
  beta = range rate / c for each station. An orbit timing error dt shifts both
  betas in time, leaving dt * (f_up * d(beta_A)/dt - f_down * d(beta_B)/dt).
  Both rates have the same sign, so the two parts partly cancel when the
  stations are close together (effective carrier f_down - f_up) and do not
  cancel when one station is at closest approach and the other far from it
  (the hop on the higher band then counts in full). Both values are printed.
  A station's own clock, latency and position errors touch only its own hop.

Assumptions (state them with any figure taken from the output)
  - geometry from doppler_pass_kinematics.py: two-body orbit, spherical
    rotating Earth, first-order Doppler, round-number orbit examples
  - each timing term is (timing error) x (largest Doppler rate of the pass),
    i.e. taken at closest approach; away from closest approach it is smaller
  - "linear sum" adds magnitudes, including A and B both at closest approach
    together with the non-cancelling orbit term: an upper bound that no single
    geometry reaches exactly
  - "root-sum-square" treats the terms as independent; the inputs are a mix
    of specification limits, typical values and assumptions, so it is an
    indication of scale, not a probability statement
  - the INPUTS are the weak part. Each situation's timing error, reference
    error and translation error is taken from the evidence reviews in
    ../reviews/ where a figure exists and is otherwise an assumption, marked
    (assumed) in the listing. No translation error has been measured for
    RS-44; the +/-2 kHz used for "uncalibrated" is an assumption
  - nothing here says a receiver would decode. Comparing a total with a
    declared search range is arithmetic: none of those ranges has been
    tested on a satellite path

Run:  python3 -I residual_budget_by_situation.py > residual_budget_by_situation.out.txt
Standard library only; imports doppler_pass_kinematics.py from its own directory.
"""

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import doppler_pass_kinematics as K  # noqa: E402

F_V = 145.9   # MHz, generic 2 m satellite-band frequency
F_U = 435.1   # MHz, generic 70 cm satellite-band frequency

ORBITS = [
    # key, name, perigee km, apogee km, inclination deg
    ("400", "400 km circular, 51.6 deg (decaying CubeSat class)", 400, 400, 51.6),
    ("500", "500 km circular, 97.4 deg (CubeSat class)", 500, 500, 97.4),
    ("fo29", "800 x 1320 km, 98.5 deg (FO-29-like), perigee", 800, 1320, 98.5),
    ("rs44", "1175 x 1510 km, 82.5 deg (RS-44-like), perigee", 1175, 1510, 82.5),
    ("ao7", "1450 km circular, 101.9 deg (AO-7-like)", 1450, 1450, 101.9),
    ("lowp", "250 x 6000 km, 63.4 deg (low-perigee example), perigee", 250, 6000, 63.4),
]


def overhead(name, hp, ha, inc):
    """Orbit and site for an exactly overhead pass at perigee (as Table 2b of the kinematics)."""
    si = math.sin(inc * K.D2R)
    argp = math.asin(min(1.0, math.sin(40.0 * K.D2R) / si)) / K.D2R
    orb = K.Orbit(name, hp, ha, inc, raan_deg=0.0, argp_deg=argp, m0_deg=0.0)
    px = orb.px
    lat = math.asin(px[2]) / K.D2R
    lon = math.atan2(px[1], px[0]) / K.D2R
    return orb, lat, lon


def el_max(orb, lat, lon, dt):
    s = K.pass_summary(orb, K.Site(lat, lon), -1800.0, 1800.0, dt=dt)
    return s


def offset_pass(orb, lat, lon, target_el):
    """Move the site east until the pass peaks at target_el degrees."""
    lo, hi = 0.0, 45.0
    for _ in range(26):
        mid = 0.5 * (lo + hi)
        s = el_max(orb, lat, lon + mid, 1.0)
        e = s['el_max'] if s else -1.0
        if e > target_el:
            lo = mid
        else:
            hi = mid
    return el_max(orb, lat, lon + 0.5 * (lo + hi), 0.25)


def geometry():
    g = {}
    for key, name, hp, ha, inc in ORBITS:
        orb, lat, lon = overhead(name, hp, ha, inc)
        for label, s in (("overhead", el_max(orb, lat, lon, 0.25)),
                         ("30 deg", offset_pass(orb, lat, lon, 30.0)),
                         ("12 deg", offset_pass(orb, lat, lon, 12.0))):
            g[(key, label)] = {
                'name': name, 'el': s['el_max'],
                'A': s['rdd_max'] / K.C,     # 1/s: fractional frequency change per second
                'J': s['rddd_max'] / K.C,    # 1/s^2
                'rr': s['rd_max'] / K.C,
            }
    return g


# Modem tone lengths (s) and the matching orthogonal spacing 1/T (Hz); 32 tones per ten-bit word.
PROFILES = [(0.160, 6.25), (0.064, 15.625), (0.032, 31.25), (0.016, 62.5)]
TONES_PER_WORD = 32

# Search ranges the application already declares (see the repository-context review).
REACH = [
    (31.25, "ordinary search, +/-31.25 Hz"),
    (593.75, "guarded coded MFSK moving window, +/-593.75 Hz"),
    (1650.0, "wide-offset 8 kHz profile, +/-1650 Hz"),
    (3500.0, "wide receive IF, +/-3500 Hz"),
    (9500.0, "wide EME 32 kHz IF, +/-9500 Hz"),
]


def reach_for(hz):
    for lim, name in REACH:
        if hz <= lim:
            return name
    return "beyond every declared range"


# Situations. Fields:
#   key, geometry, (uplink MHz, downlink MHz), description,
#   d_orb  s    orbit timing error common to both stations
#   d_a    s    sender's own timing error (clock + latency + position as time)
#   d_b    s    receiver's own timing error
#   e_a    ppm  sender's radio reference error
#   e_b    ppm  receiver's radio reference error
#   trans  Hz   translation-oscillator error left after any calibration
#   tdrift Hz/s translation-oscillator drift
#   slew   ppb/s reference drift of each radio (the application's planning figure is 4 ppb/s for a PAIR
#               on one band; here the two radios work on different bands, so each is given half)
#   iono   (Hz uplink, Hz downlink) smooth-ionosphere Doppler at the fastest point
# Sources of the inputs are given in the printed "inputs" line of each block.
VU = (F_V, F_U)   # 2 m up, 70 cm down (RS-44, FO-29)
UV = (F_U, F_V)   # 70 cm up, 2 m down (AO-7 mode B, AO-73, JO-97)
IONO_VU = (1.0, 0.3)
IONO_UV = (0.3, 1.0)
GOOD = dict(d_a=0.05, d_b=0.05, e_a=0.07, e_b=0.07, slew=2.0)
SPEC = dict(d_a=0.05, d_b=0.05, e_a=0.5, e_b=0.5, slew=2.0)
POOR = dict(d_a=1.73, d_b=1.73, e_a=0.5, e_b=0.5, slew=2.0)

SITUATIONS = [
    ("M1", "rs44", "30 deg", VU,
     "RS-44-like, 30 deg pass, elements under a day old, everything calibrated",
     dict(d_orb=0.35, trans=25.0, tdrift=0.1, iono=IONO_VU, **GOOD),
     "orbit 0.35 s: class A at 1 d, upper end of moderate (0.15-0.35 s), the convention of every moderate row."
     " Stations 0.05 s each: a 30 ms clock error and 35 ms of uncalibrated latency combined as root-sum-square"
     " (46 ms; both inferences, neither measured; their plain sum of 65 ms would add at most about 2.4 Hz). References 0.07 ppm: service tolerance 30 Hz at 440 MHz. Translation +/-25 Hz: the calibration an"
     " operator called desirable (assumed achieved). Translation drift 0.1 Hz/s: 0.085-0.111 Hz/s on FO-29 in eclipse, one pass (assumed to carry"
     " over). Radio drift 2 ppb/s each: half of the application's 4 ppb/s planning figure for an IC-7100 pair, which"
     " itself rests on one bench measurement of a different radio keyed at 10 W."),
    ("M2", "rs44", "overhead", VU,
     "RS-44-like, overhead at perigee, elements under a day old, everything calibrated",
     dict(d_orb=0.35, trans=25.0, tdrift=0.1, iono=IONO_VU, **GOOD),
     "as M1"),
    ("M3", "rs44", "overhead", VU,
     "RS-44-like, overhead, elements under a day old, nothing calibrated",
     dict(d_orb=0.35, trans=2000.0, tdrift=0.1, iono=IONO_VU, **SPEC),
     "references at the +/-0.5 ppm specification; translation +/-2 kHz (assumed: no measurement exists for RS-44;"
     " 'up to a few kilohertz' in one program's documentation; on one FO-29 pass the transponded signal was about"
     " 4.2 kHz and the beacon about 3.6 kHz above nominal)"),
    ("M4", "rs44", "overhead", VU,
     "RS-44-like, overhead, elements a week old, everything else calibrated",
     dict(d_orb=1.6, trans=25.0, tdrift=0.1, iono=IONO_VU, **GOOD),
     "orbit 1.6 s: class A at 7 d, upper end of moderate"),
    ("S1", "rs44", "overhead", VU,
     "RS-44-like, overhead, elements 30 days old (severe)",
     dict(d_orb=12.0, trans=25.0, tdrift=0.1, iono=IONO_VU, **GOOD),
     "orbit 12 s: class A at 30 d, severe (an assumption of the prediction review: twice the typical growth)"),
    ("M5", "ao7", "overhead", UV,
     "AO-7-like mode B, overhead, elements under a day old, references at specification, translation +/-1 kHz",
     dict(d_orb=0.35, trans=1000.0, tdrift=0.1, iono=IONO_UV, **SPEC),
     "orbit 0.35 s as M1. Translation +/-1 kHz (assumed; AO-7's downlink is documented as frequency-modulated when"
     " its supply sags, not quantified; one operator's 2018 file implies 1.7 kHz above nominal). The 435.1 MHz uplink"
     " of this program stands in for AO-7's 432.1 MHz, 0.7 % lower."),
    ("M6", "500", "30 deg", UV,
     "500 km CubeSat, 30 deg pass, elements under a day old, everything calibrated",
     dict(d_orb=0.65, trans=25.0, tdrift=1.2, iono=IONO_UV, **GOOD),
     "orbit 0.65 s: class B at 1 d, upper end of moderate. Translation drift 1.2 Hz/s: 600-800 Hz within a pass"
     " measured on one FUNcube beacon, spread over ten minutes (assumed to apply to the passband)"),
    ("M7", "500", "overhead", UV,
     "500 km CubeSat, overhead, elements under a day old, everything calibrated",
     dict(d_orb=0.65, trans=25.0, tdrift=1.2, iono=IONO_UV, **GOOD),
     "as M6"),
    ("S2", "500", "overhead", UV,
     "500 km CubeSat, overhead, fresh elements, FUNcube-type passband displacement not calibrated",
     dict(d_orb=0.65, trans=15000.0, tdrift=1.2, iono=IONO_UV, **SPEC),
     "translation 15 kHz: documented maximum displacement of the FUNcube-1 passband when cold"),
    ("S3", "500", "overhead", UV,
     "500 km CubeSat, overhead, elements three days old",
     dict(d_orb=3.3, trans=25.0, tdrift=1.2, iono=IONO_UV, **GOOD),
     "orbit 3.3 s: class B at 3 d, upper end of moderate"),
    ("S4", "500", "overhead", UV,
     "500 km CubeSat, overhead, elements a week old (severe), or about three days into a major storm",
     dict(d_orb=13.0, trans=25.0, tdrift=1.2, iono=IONO_UV, **GOOD),
     "orbit 13 s: class B at 7 d, severe. By the review's storm arithmetic (one satellite, altitude assumed 510 km)"
     " a storm gives 1.3 s after one day and 5.3 s after two, growing as the square of time, so about 12 s after"
     " three; a pre-storm set used after a two-day storm drifts a further 5.3 s per day"),
    ("S5", "500", "overhead", UV,
     "500 km CubeSat, overhead, fresh elements, both stations on a six-character locator and a clock 1 s off",
     dict(d_orb=0.65, trans=25.0, tdrift=1.2, iono=IONO_UV, **POOR),
     "stations 1.73 s each: 0.73 s for the far corner of a six-character locator square plus a 1 s clock error"),
    ("W1", "400", "overhead", UV,
     "400 km decaying CubeSat, overhead, elements a day old",
     dict(d_orb=3.9, trans=25.0, tdrift=1.2, iono=IONO_UV, **GOOD),
     "orbit 3.9 s: class C at 1 d, upper end of moderate"),
    ("W2", "400", "overhead", UV,
     "400 km decaying CubeSat, overhead, elements a day old (severe to worst)",
     dict(d_orb=21.0, trans=25.0, tdrift=1.2, iono=IONO_UV, **GOOD),
     "orbit 21 s: class C at 1 d, severe to worst"),
    ("H1", "lowp", "overhead", VU,
     "Hypothetical 250 x 6000 km orbit, overhead at perigee, timing error 1 s",
     dict(d_orb=1.0, trans=25.0, tdrift=0.1, iono=IONO_VU, **GOOD),
     "orbit 1 s: an illustration. No evidence was found for how well such an orbit is predicted; drag acts at every"
     " perigee, so it may be far worse"),
    ("H2", "lowp", "overhead", VU,
     "Hypothetical 250 x 6000 km orbit, overhead at perigee, timing error 10 s",
     dict(d_orb=10.0, trans=25.0, tdrift=0.1, iono=IONO_VU, **GOOD),
     "orbit 10 s: an illustration"),
]


def budget(g, fu, fd, p):
    A, J = g['A'], g['J']
    fu_hz, fd_hz = fu * 1e6, fd * 1e6
    fhi, fdiff = max(fu_hz, fd_hz), abs(fd_hz - fu_hz)
    off = [
        ("orbit timing, stations apart (higher band in full)", p['d_orb'] * fhi * A),
        ("sender's own timing, uplink band", p['d_a'] * fu_hz * A),
        ("receiver's own timing, downlink band", p['d_b'] * fd_hz * A),
        ("sender's radio reference, uplink band", p['e_a'] * 1e-6 * fu_hz),
        ("receiver's radio reference, downlink band", p['e_b'] * 1e-6 * fd_hz),
        ("satellite translation oscillator", p['trans']),
        ("ionospheric Doppler, both hops", p['iono'][0] + p['iono'][1]),
    ]
    off_coloc = p['d_orb'] * fdiff * A
    drift = [
        ("orbit timing, stations apart", p['d_orb'] * fhi * J),
        ("sender's own timing", p['d_a'] * fu_hz * J),
        ("receiver's own timing", p['d_b'] * fd_hz * J),
        ("translation-oscillator drift", p['tdrift']),
        ("both radios' reference drift", p['slew'] * 1e-9 * (fu_hz + fd_hz)),
    ]
    return off, off_coloc, drift


def main():
    print(__doc__)
    g = geometry()

    print("=" * 110)
    print("TABLE A. Geometry used. A = largest range acceleration / c; J = largest rate of change of range acceleration / c.")
    print("Hz per second of timing error = carrier x A; Hz/s per second of timing error = carrier x J.")
    print("=" * 110)
    print("orbit example                                             | pass      | max el | A ppm/s | J ppm/s^2 |"
          " Hz per s at 145.9 | Hz per s at 435.1 | Hz/s per s at 145.9 | Hz/s per s at 435.1")
    for key, name, hp, ha, inc in ORBITS:
        for lab in ("overhead", "30 deg", "12 deg"):
            x = g[(key, lab)]
            print(f"{name:57s} | {lab:9s} | {x['el']:6.1f} | {1e6*x['A']:7.4f} | {1e6*x['J']:9.6f} |"
                  f" {F_V*1e6*x['A']:17.1f} | {F_U*1e6*x['A']:17.1f} | {F_V*1e6*x['J']:19.3f} | {F_U*1e6*x['J']:19.3f}")

    print("\n" + "=" * 110)
    print("TABLE B. Timing error (s) at which a residual reaches a stated size, at closest approach.")
    print("(1) 'offset = 1 bin': the predicted frequency is one tone spacing off (a search dimension, not a loss).")
    print("(2) 'word moves 1/2 bin': the residual drift carries the signal half a tone spacing during one 32-tone word,")
    print("    the scale at which a receiver that searches offset only, per word, begins to lose energy.")
    print("Tone length T, spacing 1/T, word 32 T: movement in bins = 32 x drift x T^2, so short tones gain as T^2.")
    print("=" * 110)
    for f in (F_U, F_V):
        print(f"\nCarrier {f} MHz (one hop)")
        print("orbit example                                             | pass      |"
              + "".join(f" T={1e3*T:.0f} ms: offset 1 bin | word 1/2 bin |" for T, _ in PROFILES))
        for key, name, hp, ha, inc in ORBITS:
            for lab in ("overhead", "30 deg", "12 deg"):
                x = g[(key, lab)]
                row = f"{name:57s} | {lab:9s} |"
                for T, sp in PROFILES:
                    d_off = sp / (f * 1e6 * x['A'])
                    d_mov = 0.5 * sp / (f * 1e6 * x['J'] * TONES_PER_WORD * T)
                    row += f" {d_off:19.3f} s | {d_mov:10.2f} s |"
                print(row)

    print("\n" + "=" * 110)
    print("TABLE C. Term-by-term budget by situation (inverting transponder, both stations correcting their own hop).")
    print("M = moderate, S = severe, W = worst found in the evidence, H = hypothetical orbit.")
    print("=" * 110)
    rows = []
    for key, okey, geo, (fu, fd), desc, p, src in SITUATIONS:
        x = g[(okey, geo)]
        off, off_coloc, drift = budget(x, fu, fd, p)
        lin = sum(v for _, v in off)
        rss = math.sqrt(sum(v * v for _, v in off))
        const = off[3][1] + off[4][1] + off[5][1]
        timing = off[0][1] + off[1][1] + off[2][1]
        dlin = sum(v for _, v in drift)
        print(f"\n{key}. {desc}")
        print(f"    geometry: {x['name']}, {geo} pass ({x['el']:.1f} deg); uplink {fu} MHz, downlink {fd} MHz")
        print(f"    inputs: orbit timing {p['d_orb']} s; sender {p['d_a']} s, receiver {p['d_b']} s; references"
              f" {p['e_a']} and {p['e_b']} ppm; translation {p['trans']:.0f} Hz, drifting {p['tdrift']} Hz/s;"
              f" radio drift {p['slew']} ppb/s each")
        print(f"    basis: {src}")
        print("    offset terms (Hz):")
        for n, v in off:
            print(f"      {n:52s} {v:10.1f}")
        print(f"      {'(orbit timing if the stations are at one place instead)':52s} {off_coloc:10.1f}")
        print(f"      {'linear sum':52s} {lin:10.1f}   of which constant over the pass {const:.1f}, following the Doppler-rate curve {timing:.1f}")
        print(f"      {'root-sum-square':52s} {rss:10.1f}")
        print("    drift terms (Hz/s):")
        for n, v in drift:
            print(f"      {n:52s} {v:10.3f}")
        print(f"      {'linear sum':52s} {dlin:10.3f}")
        rows.append((key, desc, lin, rss, const, timing, dlin))

    print("\n" + "=" * 110)
    print("TABLE D. Summary. 'Encloses' names the narrowest search range the application already declares whose")
    print("half-width is at least the linear-sum offset. That is arithmetic on declared ranges: none has been run on a")
    print("satellite path, and the ranges differ in tone spacing, sample rate and cost. Movement is drift x word length,")
    print("in tone spacings, for a one-copy word of the longest (160 ms, 6.25 Hz) and shortest (16 ms, 62.5 Hz) tones.")
    print("=" * 110)
    print("key | offset: linear sum Hz | rss Hz | constant part Hz | timing part Hz | drift Hz/s |"
          " movement, 5.12 s word, 6.25 Hz bins | movement, 0.512 s word, 62.5 Hz bins | encloses the linear sum")
    for key, desc, lin, rss, const, timing, dlin in rows:
        print(f"{key:3s} | {lin:21.0f} | {rss:6.0f} | {const:16.0f} | {timing:14.0f} | {dlin:10.2f} |"
              f" {dlin*5.12/6.25:35.2f} | {dlin*0.512/62.5:36.4f} | {reach_for(lin)}")
    print()
    for key, desc, *_ in rows:
        print(f"  {key}: {desc}")

    print("\n" + "=" * 110)
    print("TABLE E. For scale: no correction at either station (two stations, inverting 145.9/435.1 MHz pair).")
    print("Bound on the net shift = (f_up + f_down) x largest range rate / c; largest net rate = higher band x A.")
    print("=" * 110)
    for key, name, hp, ha, inc in ORBITS:
        x = g[(key, "overhead")]
        print(f"{name:57s}: +/-{(F_V+F_U)*1e6*x['rr']:7.0f} Hz, up to {F_U*1e6*x['A']:6.1f} Hz/s")


if __name__ == "__main__":
    main()
