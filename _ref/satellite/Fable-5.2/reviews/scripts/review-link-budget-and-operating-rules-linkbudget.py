#!/usr/bin/env python3
"""Link-budget arithmetic for the review
`review-link-budget-and-operating-rules.md` (17 December 2026).

THEORETICAL / DERIVED VALUES.  Standard library only; run as

    python3 -I review-link-budget-and-operating-rules-linkbudget.py

Everything printed here is [derived] from the inputs listed below.  Inputs
marked DOC come from a document opened for the review; inputs marked ASSUMED
are the reviewer's scenario values and are NOT measurements.  The purpose is
to show orders of magnitude and which leg limits, not to predict a particular
pass.  Fading, antenna nulls, spin and AGC action can each move a result by
5 to 20 dB (see the review text).

Model
-----
Bent-pipe linear transponder, gain Gt, peak envelope output PEP, passband Bp.

  uplink    C/N0_up   = EIRP_g - FSPL(f_up, R) - L + Gs + 228.6 - 10log(T_sat)
  output    P_out     = min(P_in * Gt, PEP)             (no other users)
  downlink  C/N0_down = P_out + Gs - FSPL(f_dn, R) - L + Gg + 228.6 - 10log(T_g)
  total     1/(C/N0)  = 1/(C/N0_up) + 1/(C/N0_down)

The transponder re-radiates its own receiver noise.  The share of PEP that is
noise when nobody is transmitting is called eta here (ASSUMED except AO-7,
where it follows from the documented sensitivity).  eta fixes Gt:

  Gt = eta * PEP / (k * T_sat * Bp)

When a strong user holds the AGC at PEP, every other signal's output is
PEP * (its input power / total input power).
"""
import math

K_DBW = -228.6          # Boltzmann constant, dBW/K/Hz
RE = 6371.0             # km, mean Earth radius


def db(x):
    return 10.0 * math.log10(x)


def undb(x):
    return 10.0 ** (x / 10.0)


def fspl(f_mhz, r_km):
    """Free-space path loss, dB."""
    return 32.45 + 20.0 * math.log10(f_mhz) + 20.0 * math.log10(r_km)


def slant(h_km, el_deg):
    """Slant range for circular altitude h at elevation el."""
    e = math.radians(el_deg)
    return math.sqrt((RE + h_km) ** 2 - (RE * math.cos(e)) ** 2) - RE * math.sin(e)


def combine(a_db, b_db):
    return -db(undb(-a_db) + undb(-b_db))


def dish_gain(d_m, f_mhz, eff=0.55):
    lam = 299.792458 / f_mhz
    return db(eff * (math.pi * d_m / lam) ** 2)


def hdr(t):
    print()
    print("=" * 78)
    print(t)
    print("=" * 78)


# ---------------------------------------------------------------- inputs
F_V = 145.95            # MHz, 2 m satellite segment
F_U = 435.80            # MHz, 70 cm satellite segment
F_S = 2400.25           # MHz, QO-100 NB uplink centre
F_X = 10489.75          # MHz, QO-100 NB downlink centre

L_MISC = 4.0            # dB ASSUMED: 3 dB polarisation/pointing + ~1 dB
                        # atmosphere and ionosphere (link model v2.5.5 tables:
                        # gases 1.1 dB at 10 deg, 0.4 dB at 30 deg; ionosphere
                        # 0.7 dB at 146 MHz, 0.4 dB at 438 MHz)  DOC + ASSUMED
G_SAT = 0.0             # dBi ASSUMED: whips / canted turnstile toward user
G_OMNI = 0.0            # dBic ASSUMED: turnstile/eggbeater/QFH class, averaged

RANGES = [500, 1000, 1500, 2000, 3000, 4000]

# ------------------------------------------------------------ 1. path loss
hdr("1. Free-space path loss, dB  [derived]")
print("%8s %10s %10s %12s" % ("R km", "145.95MHz", "435.80MHz", "difference"))
for r in RANGES:
    print("%8d %10.1f %10.1f %12.1f" % (r, fspl(F_V, r), fspl(F_U, r),
                                         fspl(F_U, r) - fspl(F_V, r)))
print()
print("QO-100 (geostationary), sub-satellite point to edge of coverage:")
print("%8s %10s %10s" % ("R km", "2400.25", "10489.75"))
for r in (35786, 38000, 40000, 41680):
    print("%8d %10.1f %10.1f" % (r, fspl(F_S, r), fspl(F_X, r)))

# ---------------------------------------------------------- 2. slant range
hdr("2. Slant range versus altitude and elevation, km  [derived]")
print("%-28s %6s %6s %6s %6s %6s" % ("altitude", "90deg", "30deg", "10deg",
                                      "5deg", "0deg"))
for name, h in (("500 km (MESAT-1 class)", 500), ("600 km (FUNcube class)", 600),
                ("770 km (XW-3, DOC)", 770.1), ("800 km (FO-29 perigee)", 800),
                ("1175 km (RS-44 perigee, DOC)", 1175),
                ("1320 km (FO-29 apogee)", 1320),
                ("1450 km (AO-7, DOC)", 1450),
                ("1511 km (RS-44 apogee, DOC)", 1511)):
    print("%-28s %6.0f %6.0f %6.0f %6.0f %6.0f" % (
        name, slant(h, 90), slant(h, 30), slant(h, 10), slant(h, 5), slant(h, 0)))

# ------------------------------------------------------- 3. noise scenarios
hdr("3. Noise temperature scenarios")
print("External noise figure Fam = c - d*log10(f_MHz), Ta = 290*10^(Fam/10).")
print("Constants as the reviewer recalls them from Rec. ITU-R P.372; the")
print("Recommendation could NOT be opened in this pass (file too large), so")
print("treat this block as ASSUMED until checked.  Man-made curves are for a")
print("ground-level vertical antenna and are extrapolated above 250 MHz.")
for name, c, d in (("city/business", 76.8, 27.7), ("residential", 72.5, 27.7),
                   ("rural", 67.2, 27.7), ("quiet rural", 53.6, 28.6),
                   ("galactic", 52.0, 23.0)):
    row = []
    for f in (F_V, F_U):
        fam = c - d * math.log10(f)
        row.append("%6.1f dB %7.0f K" % (fam, 290.0 * undb(fam)))
    print("  %-14s 145.95: %s   435.80: %s" % (name, row[0], row[1]))
print()
print("Link model v2.5.5 sky-noise tool at 437.5 MHz (DOC): galactic 20 to 84 K.")
print()
print("Receive-system temperature referred to the antenna terminals:")
print("  Tsys = Ta + (L-1)*290 + L*Trx,   L = feed loss ahead of first amplifier")


def tsys(ta, loss_db, nf_db):
    l = undb(loss_db)
    trx = 290.0 * (undb(nf_db) - 1.0)
    return ta + (l - 1.0) * 290.0 + l * trx


for label, ta, loss, nf in (
        ("435 MHz, mast-head preamp NF 0.8 dB, 0.2 dB ahead, Ta 150 K", 150, 0.2, 0.8),
        ("435 MHz, mast-head preamp NF 0.8 dB, 0.2 dB ahead, Ta 400 K", 400, 0.2, 0.8),
        ("435 MHz, no preamp, 1.5 dB coax, radio NF 4 dB, Ta 150 K", 150, 1.5, 4.0),
        ("435 MHz, no preamp, 3.0 dB coax, radio NF 4 dB, Ta 150 K", 150, 3.0, 4.0),
        ("145 MHz, mast-head preamp NF 0.8 dB, 0.2 dB ahead, Ta 500 K", 500, 0.2, 0.8),
        ("145 MHz, mast-head preamp NF 0.8 dB, 0.2 dB ahead, Ta 1500 K", 1500, 0.2, 0.8),
        ("145 MHz, mast-head preamp NF 0.8 dB, 0.2 dB ahead, Ta 5000 K", 5000, 0.2, 0.8),
        ("145 MHz, no preamp, 1.5 dB coax, radio NF 4 dB, Ta 500 K", 500, 1.5, 4.0),
        ("145 MHz, no preamp, 1.5 dB coax, radio NF 4 dB, Ta 1500 K", 1500, 1.5, 4.0)):
    t = tsys(ta, loss, nf)
    print("  %-62s Tsys %6.0f K (%5.1f dBK)" % (label, t, db(t)))
print("All Ta, NF and loss values above are ASSUMED scenario inputs.")

TG_U = (("quiet+preamp", 300.0), ("typical", 600.0), ("no preamp", 1400.0))
TG_V = (("quiet+preamp", 600.0), ("suburban", 1500.0), ("noisy", 5000.0))

# -------------------------------------------- 4. AO-7 documented sensitivity
hdr("4. AO-7 transponder gain from the AMSAT AO-7 page  [derived from DOC]")
mi2000 = 2000 * 1.609344
print("Documented: Mode A  -100 dBm at repeater input -> 1 W out; needs about")
print("            90 W EIRP at 2000 miles with 3 dB polarisation mismatch.")
print("            Mode B  about 50 W EIRP -> 3 W out at 2000 miles, 3 dB mismatch.")
p_in_a = db(90.0) + 30 - fspl(145.90, mi2000) - 3.0
print("Mode A check: 90 W EIRP = %.1f dBm; FSPL(145.9 MHz, %.0f km) = %.1f dB;"
      % (db(90.0) + 30, mi2000, fspl(145.90, mi2000)))
print("  input with 0 dBi = %.1f dBm (document says about -100 dBm)" % p_in_a)
print("  Mode A gain = 30 dBm - (-100 dBm) = 130 dB")
p_in_b = db(50.0) + 30 - fspl(432.15, mi2000) - 3.0
g_b = db(3.0) + 30 - p_in_b
print("Mode B: 50 W EIRP = %.1f dBm; FSPL(432.15 MHz, %.0f km) = %.1f dB;"
      % (db(50.0) + 30, mi2000, fspl(432.15, mi2000)))
print("  input with 0 dBi = %.1f dBm; 3 W = %.1f dBm; gain = %.1f dB"
      % (p_in_b, db(3.0) + 30, g_b))
eirp_full = db(8.0) + 30 - g_b + fspl(432.15, mi2000) + 3.0
print("  8 W PEP reached at input %.1f dBm = EIRP %.1f dBm (%.0f W) at 2000 miles"
      % (db(8.0) + 30 - g_b, eirp_full, undb(eirp_full - 30)))
for tsat in (600.0, 1500.0):
    n_out = K_DBW + db(tsat) + db(50e3) + g_b       # dBW in 50 kHz
    print("  Tsat %4.0f K ASSUMED: noise out in 50 kHz = %.1f dBW (%.0f mW),"
          " eta = %.1f dB re 8 W" % (tsat, n_out, 1000 * undb(n_out),
                                       n_out - db(8.0)))
for target_mw in (200.0, 20.0, 2.0):
    p_in = db(target_mw) - g_b                       # dBm
    for r in (1500, 3000):
        e = p_in + fspl(432.15, r) + L_MISC
        print("  %5.0f mW out (beacon is 200 mW) at R=%d km needs EIRP %.1f dBm"
              " = %.3f W" % (target_mw, r, e, undb(e - 30)))

# ------------------------------------------------- 5. downlink per watt out
hdr("5. Downlink C/N0 at an omni ground station per 1 W of transponder output"
    "\n   assigned to the signal, dB-Hz  [derived; Gs 0 dBi, Gg 0 dBic, L 4 dB]")


def cn0_down(p_dbw, f, r, tg, gg=G_OMNI, gs=G_SAT, l=L_MISC):
    return p_dbw + gs - fspl(f, r) - l + gg - K_DBW - db(tg)


print("435.80 MHz downlink (RS-44, FO-29, MO-122, XW-3 class)")
print("%8s " % "R km" + " ".join("%14s" % ("%s %dK" % (n, t)) for n, t in TG_U))
for r in RANGES:
    print("%8d " % r + " ".join("%14.1f" % cn0_down(0.0, F_U, r, t) for n, t in TG_U))
print("145.95 MHz downlink (AO-7 B, AO-73, JO-97, XW-2/CAS-4 class)")
print("%8s " % "R km" + " ".join("%14s" % ("%s %dK" % (n, t)) for n, t in TG_V))
for r in RANGES:
    print("%8d " % r + " ".join("%14.1f" % cn0_down(0.0, F_V, r, t) for n, t in TG_V))
print("Scale: subtract 10 dB per decade of output power (100 mW: -10, 10 mW: -20).")
print("SNR in 2.4 kHz = C/N0 - 33.8;  SNR in 2500 Hz (WSJT) = C/N0 - 34.0.")

hdr("5b. Cases: (a) reference full-power user, (b) 10/20/30 dB weaker"
    "\n    downlink C/N0 at omni, dB-Hz  [derived; reference powers ASSUMED]")
CASES = (
    # name, f_down, reference output W, basis, ranges, ground temps
    ("RS-44 (5 W PEP DOC), ref 1 W = 20% of PEP ASSUMED", F_U, 1.0,
     (1200, 2000, 3000, 4000), TG_U),
    ("AO-7 B (8 W PEP DOC), ref 3 W = documented drive point", F_V, 3.0,
     (1450, 2000, 3000, 4000), TG_V),
    ("AO-7 B, ref 0.2 W = beacon power DOC", F_V, 0.2,
     (1450, 2000, 3000, 4000), TG_V),
    ("FO-29 (1 W PEP DOC), ref 0.1 W = beacon power", F_U, 0.1,
     (800, 2000, 3000, 4000), TG_U),
    ("AO-73/JO-97 (0.3 W PEP DOC), ref 0.1 W ASSUMED", F_V, 0.1,
     (600, 1000, 2000, 2800), TG_V),
    ("XW-3 class (0.1 W PEP DOC), ref 0.03 W ASSUMED", F_U, 0.03,
     (770, 1000, 2000, 3200), TG_U),
)
for name, f, pref, rr, tgs in CASES:
    print()
    print(name)
    for tn, tg in (tgs[0], tgs[2]):
        print("  ground Tsys %s %d K" % (tn, tg))
        print("  %8s %8s %8s %8s %8s   %s" % ("R km", "(a)", "-10 dB", "-20 dB",
                                              "-30 dB", "(a) SNR in 2.4 kHz"))
        for r in rr:
            a = cn0_down(db(pref), f, r, tg)
            print("  %8d %8.1f %8.1f %8.1f %8.1f   %+6.1f dB" % (
                r, a, a - 10, a - 20, a - 30, a - db(2400.0)))

# --------------------------------------------------------------- 6. uplink
hdr("6. Uplink C/N0 at the satellite receiver, dB-Hz  [derived; Gs 0 dBi, L 4 dB]")


def cn0_up(eirp_dbw, f, r, tsat, gs=G_SAT, l=L_MISC):
    return eirp_dbw - fspl(f, r) - l + gs - K_DBW - db(tsat)


EIRPS = (("5 W to 0 dBi omni, 1.5 dB feed", db(5.0) - 1.5),
         ("1 W", db(1.0) - 1.5), ("100 mW", db(0.1) - 1.5),
         ("10 mW", db(0.01) - 1.5), ("1 mW", db(0.001) - 1.5))
for band, f, tsats in (("145.95 MHz uplink (V/u: RS-44, FO-29, MO-122)", F_V,
                        (1000.0, 3000.0)),
                       ("435.80 MHz uplink (U/v: AO-7 B, FUNcube, XW-2)", F_U,
                        (600.0, 1500.0))):
    for tsat in tsats:
        print()
        print("%s, Tsat %d K ASSUMED" % (band, tsat))
        print("  %-32s %8s " % ("ground EIRP", "dBW") +
              " ".join("%7d" % r for r in (1000, 2000, 3000, 4000)))
        for n, e in EIRPS:
            print("  %-32s %8.1f " % (n, e) + " ".join(
                "%7.1f" % cn0_up(e, f, r, tsat) for r in (1000, 2000, 3000, 4000)))
        print("  EIRP that equals the transponder noise in 2.4 kHz"
              " (C/N0_up = 33.8 dB-Hz):")
        for r in (1000, 2000, 3000, 4000):
            e = 33.8 - cn0_up(0.0, f, r, tsat)
            print("    R=%4d km: %6.1f dBW = %8.2f mW; 10 dB below: %7.3f mW"
                  % (r, e, 1000 * undb(e), 100 * undb(e)))

# ------------------------------------------------- 7. end-to-end examples
hdr("7. End-to-end examples with no other users  [derived; eta ASSUMED]")


def end_to_end(label, f_up, f_dn, pep_w, bp_hz, tsat, eta_db, tg, r):
    gt = eta_db + db(pep_w) - (K_DBW + db(tsat) + db(bp_hz))
    ped_density = K_DBW + db(tsat) + gt                 # dBW/Hz at output
    y = cn0_down(ped_density, f_dn, r, tg)              # pedestal / ground N0
    print()
    print("%s  R=%d km" % (label, r))
    print("  eta %.0f dB -> Gt %.1f dB; pedestal is %+.1f dB re ground noise"
          " (omni, Tg %d K); with a 12 dBic Yagi %+.1f dB"
          % (eta_db, gt, y, tg, y + 12.0))
    print("  %-10s %8s %9s %9s %9s %10s %12s" % (
        "EIRP", "C/N0up", "Pout mW", "C/N0dn", "total", "SNR 2500", "in 6.25 Hz"))
    for n, e in EIRPS:
        up = cn0_up(e, f_up, r, tsat)
        p_in = e - fspl(f_up, r) - L_MISC + G_SAT
        p_out = min(p_in + gt, db(pep_w))
        dn = cn0_down(p_out, f_dn, r, tg)
        tot = combine(up, dn)
        print("  %-10s %8.1f %9.3f %9.1f %9.1f %+10.1f %+12.1f" % (
            n.split(" to")[0], up, 1000 * undb(p_out), dn, tot,
            tot - db(2500.0), tot - db(6.25)))


for eta in (-10.0, -20.0):
    for r in (1500, 3000):
        end_to_end("RS-44-like V/u: 5 W PEP, 60 kHz, Tsat 1000 K, omni Tg 300 K",
                   F_V, F_U, 5.0, 60e3, 1000.0, eta, 300.0, r)
end_to_end("RS-44-like V/u, no preamp: omni Tg 1400 K",
           F_V, F_U, 5.0, 60e3, 1000.0, -20.0, 1400.0, 3000)
for eta in (-10.0, -20.0):
    end_to_end("FUNcube-like U/v: 0.3 W PEP, 20 kHz, Tsat 600 K, omni Tg 1500 K",
               F_U, F_V, 0.3, 20e3, 600.0, eta, 1500.0, 1500)
end_to_end("AO-7 B (gain from DOC, eta -16.8 dB at Tsat 600 K), omni Tg 1500 K",
           432.15, F_V, 8.0, 50e3, 600.0, -16.8, 1500.0, 3000)

# ------------------------------------------------------ 8. AGC power share
hdr("8. Weak signal while a strong user holds the AGC at PEP  [derived]")
print("P_out(weak) = PEP * P_in(weak)/P_in(total).  Same range assumed for both.")
print("RS-44-like, 5 W PEP, 435.8 MHz downlink, omni Tg 300 K, R = 2000 km")
print("%-26s %-12s %10s %10s %10s" % ("strong user EIRP", "weak EIRP", "Pout mW",
                                       "C/N0dn", "SNR 2500"))
for sname, s in (("25 W (5 W + 7 dBi)", db(25.0)), ("100 W", db(100.0)),
                 ("1 kW (alligator)", db(1000.0))):
    for wname, w in (("1 W", 0.0), ("100 mW", -10.0), ("10 mW", -20.0)):
        share = w - db(undb(s) + undb(w))
        p_out = db(5.0) + share
        dn = cn0_down(p_out, F_U, 2000, 300.0)
        print("%-26s %-12s %10.3f %10.1f %+10.1f" % (
            sname, wname, 1000 * undb(p_out), dn, dn - db(2500.0)))
print()
print("Gain reduction seen by every other signal when one user is X dB above")
print("the level that just reaches PEP: X dB (ideal AGC).  Example: a station")
print("that needs 25 W EIRP for full output but radiates 1 kW drops the")
print("passband by %.0f dB." % (db(1000.0) - db(25.0)))

# -------------------------------------------------- 9. processing gain
hdr("9. Bandwidth ratios and decoding thresholds  [derived]")
print("%10s %14s %14s" % ("tone Hz", "re 2400 Hz dB", "re 2500 Hz dB"))
for b in (6.25, 15.625, 31.25, 62.5, 125.0):
    print("%10.3f %14.1f %14.1f" % (b, db(2400.0 / b), db(2500.0 / b)))
print()
print("Thresholds quoted in a 2500 Hz reference (WSJT-X 2.7.0 guide, Table 7;")
print("FT4/FT8 also QEX 2020), converted to C/N0 and to SNR in other widths:")
print("%-10s %9s %9s %12s %12s %10s" % ("mode", "SNR2500", "C/N0", "in 6.25 Hz",
                                        "in 2400 Hz", "Tx s"))
for m, s, tx in (("FT4", -17.5, 5.04), ("FT8", -21.0, 12.6),
                 ("FT8 (QEX)", -20.8, 12.6), ("JT65A", -25.0, 46.8),
                 ("JT9A", -26.0, 49.0), ("Q65-15A", -22.2, 12.8),
                 ("Q65-60A", -27.6, 51.0), ("WSPR", -31.0, 110.6),
                 ("FST4-60", -28.1, 51.8)):
    c = s + db(2500.0)
    print("%-10s %+9.1f %9.1f %+12.1f %+12.1f %10.1f" % (
        m, s, c, c - db(6.25), c - db(2400.0), tx))
print()
print("Energy per tone for a 160 ms tone: Es/N0 = C/N0 + 10log(0.160) = C/N0 %.1f dB"
      % db(0.160))
for c in (10.0, 13.0, 16.0, 20.0, 25.0, 30.0):
    print("  C/N0 %4.1f dB-Hz: Es/N0 (160 ms) %+5.1f dB; SNR in 6.25 Hz %+5.1f dB;"
          " in 2400 Hz %+5.1f dB" % (c, c + db(0.160), c - db(6.25), c - db(2400.0)))
print()
print("Share of a 100 kHz, 1 W transponder (FO-29 class) taken by a signal whose")
print("power equals the pedestal noise in 2.4 kHz, if the pedestal is eta of PEP:")
for eta in (-10.0, -20.0):
    share = eta + db(2400.0 / 100e3)
    print("  eta %.0f dB: %.1f dB re PEP = %.3f mW of 1000 mW" % (
        eta, share, 1000 * undb(share)))

# ----------------------------------------------------------- 10. QO-100
hdr("10. QO-100 narrowband comparison  [derived from measured values]")
g60x = dish_gain(0.60, F_X, 0.60)
g75s = dish_gain(0.75, F_S, 0.55)
g60s = dish_gain(0.60, F_S, 0.55)
print("Dish gains: 60 cm at 10489.75 MHz (60%% eff.) %.1f dBi;" % g60x)
print("            75 cm at 2400.25 MHz (55%%) %.1f dBi (AMSAT-DL quotes 22.5 dBi);"
      % g75s)
print("            60 cm at 2400.25 MHz (55%%) %.1f dBi" % g60s)
print()
print("Estevez, March 2019 (one station, 95 cm dish off focus, 'comparable to")
print("60 cm'): BPSK beacon C/N0 at the transponder 48 dB-Hz; transponder noise")
print("-1.5 dB re his receiver noise; total degradation 3.5 dB.")
cn0_t = 48.0
y = -1.5
dn = cn0_t + y
print("  implied downlink-only C/N0 = 48 + (-1.5) = %.1f dB-Hz; total %.1f dB-Hz"
      % (dn, combine(cn0_t, dn)))
for gant, label in ((0.0, "0 dBi omni"), (10.0, "10 dBi wide-beam horn"),
                    (20.0, "20 dBi small patch array")):
    d = dn - (g60x - gant)
    t = combine(cn0_t, d)
    print("  beacon-level signal on a %-24s C/N0 %5.1f dB-Hz (%+5.1f dB in 2500 Hz)"
          % (label + ":", t, t - db(2500.0)))
print()
print("Uplink: 2 W into a 60 cm dish was reported as ample for SSB (AMSAT-DL")
print("slide, operator report).  EIRP = %.1f dBW." % (db(2.0) + g60s))
for p, g, label in ((5.0, 0.0, "5 W to a 0 dBi omni"),
                    (5.0, 8.0, "5 W to an 8 dBi patch"),
                    (0.5, 0.0, "0.5 W to a 0 dBi omni")):
    e = db(p) + g
    print("  %-24s EIRP %5.1f dBW = %5.1f dB below that station"
          % (label + ":", e, db(2.0) + g60s - e))
print("Visibility: geostationary at 25.9 E is above the horizon only where the")
print("great-circle angle to the sub-satellite point is under about 81.3 deg.")
for place, lat, lon in (("Bochum 51.5N 7.2E", 51.5, 7.2),
                        ("Caribou, Maine 46.9N 68.0W", 46.9, -68.0),
                        ("Washington DC 38.9N 77.0W", 38.9, -77.0)):
    c = math.degrees(math.acos(math.cos(math.radians(lat)) *
                               math.cos(math.radians(lon - 25.9))))
    print("  %-28s central angle %5.1f deg -> %s" % (
        place, c, "visible" if c < 81.3 else "below horizon"))

# ------------------------------------ 11. pedestal-referenced general table
hdr("11. Total C/N0 at the ground station versus (rho, Y)  [derived]")
print("rho = signal power relative to the transponder's own noise in 2.4 kHz,")
print("      measured at the transponder (so C/N0_up = 33.8 dB-Hz + rho).")
print("Y   = transponder noise pedestal relative to the ground receiver's own")
print("      noise, as received (section 7 gives Y for omni scenarios:")
print("      about +0.3 dB best case to about -22 dB worst case).")
print("C/N0_total = C/N0_up - 10log(1 + 1/Y).  No gain knowledge is needed.")
YS = (6.0, 0.0, -6.0, -10.0, -16.0, -22.0)
print("%-34s " % "rho" + " ".join("%8s" % ("Y%+d" % y) for y in YS))
for label, rho in (("+20 dB (ordinary SSB user)", 20.0), ("  0 dB (equal to pedestal)", 0.0),
                   ("-10 dB", -10.0), ("-15 dB ('audible' limit, WSJT)", -15.0),
                   ("-21 dB (FT8 threshold level)", -21.0),
                   ("-26 dB ('visible' limit, WSJT)", -26.0)):
    up = db(2400.0) + rho
    print("%-34s " % label + " ".join(
        "%8.1f" % (up - db(1.0 + undb(-y))) for y in YS))
print()
print("Same table as Es/N0 for one 160 ms tone (subtract 8.0 dB):")
for label, rho in (("-10 dB", -10.0), ("-15 dB", -15.0), ("-21 dB", -21.0),
                   ("-26 dB", -26.0)):
    up = db(2400.0) + rho
    print("%-34s " % label + " ".join(
        "%+8.1f" % (up - db(1.0 + undb(-y)) + db(0.160)) for y in YS))
print()
print("The 'audible' (-15 dB) and 'visible on a waterfall' (-26 dB) limits are")
print("the WSJT-X 2.7.0 guide's statements, quoted in a 2500 Hz reference; the")
print("0.2 dB difference between 2400 and 2500 Hz is ignored here.")
