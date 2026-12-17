#!/usr/bin/env python3
"""11-morse_timing_mechanisms.py -- THEORETICAL / DERIVED calculations supporting
research note 11 (keying instruments, keyer electronics and motor timing).

Stdlib only.  Run:  python3 -I 11-morse_timing_mechanisms.py > 11-morse_timing_mechanisms_output.txt

Every section states its assumptions.  Nothing here is a measurement of real
operators; measured inputs are quoted from the cited sources and labelled.
Sources (full entries in research_notes/11-keying-instruments-and-motor-timing.md):
  ITU-R M.1677-1 (2009); Bloom, QEX Apr 1990 pp. 8-9 (PARIS 50 units, Farnsworth);
  Bryan & Harter 1897 Psychol. Rev. 4:27-53 (Table I, Table V, dispatcher K rates);
  Green, Ivry & Woodruff-Pak 1999 Psychol. Sci. 10:19-23 (tapping Weber fraction 0.039);
  Wing & Kristofferson 1973 (two-level timing model); K3NG keyer source (2026 master);
  K1EL WinKeyer3 datasheet rev 1.3 (2019); K6XX "Better QSK" (1998); W5WVO Elecraft list 2010;
  DL4YHF Remote CW Keyer documentation (2026); Kenwood TS-990S manual p. 98.
"""
import math
import random
import statistics

random.seed(11)


def dit_ms(wpm):
    """PARIS convention: 50 units per word, so unit = 1200/wpm ms (Bloom 1990)."""
    return 1200.0 / wpm


def hdr(t):
    print()
    print("=" * 78)
    print(t)
    print("=" * 78)


# ---------------------------------------------------------------------------
hdr("1. Nominal ITU-R M.1677-1 durations vs speed (PARIS 50-unit word) [definitional]")
print("ITU-R M.1677-1 s.2: dash=3 dots, intra-char gap=1, letter gap=3, word gap=7.")
print("ITU text defines no speed unit; PARIS/50 units comes from ARRL (Bloom 1990).")
print("PARIS = .--. .- .-. .. ... -> 14 key closures per 50 units.")
print(f"{'WPM':>4} {'dit':>7} {'dah':>7} {'lsp':>7} {'wsp':>7} {'dit-train Hz':>12} {'PARIS closures/s':>17}")
for w in (5, 10, 13, 15, 18, 20, 25, 30, 35, 40, 50, 60):
    u = dit_ms(w)
    f_train = 1000.0 / (2 * u)          # dit+gap period = 2 units
    closures = 14.0 / (50 * u / 1000.0)  # average key closures per second for PARIS
    print(f"{w:>4} {u:7.1f} {3*u:7.1f} {3*u:7.1f} {7*u:7.1f} {f_train:12.2f} {closures:17.2f}")
print("Measured comparison (Bryan & Harter 1897, American Morse, straight key/sounder):")
print("  dispatcher K: 416-429 key impacts/min at 39-42 wpm -> 7.2 impacts/s (their figure);")
print("  contest winner 49 wpm extrapolated by them to ~8.1 impacts/s.")
print("Derived: 7.2-8.1 closures/s equals PARIS closure density at "
      f"{7.2/0.2333:.0f}-{8.1/0.2333:.0f} WPM International (closures/s = 14*W/60 = 0.2333*W).")
print("  Caveat: American Morse has more dots and shorter dashes; the equivalence is only indicative.")

# ---------------------------------------------------------------------------
hdr("2. Generalized Weber law for produced durations [THEORETICAL extrapolation]")
print("Model: var(T) = (k*T)^2 + s0^2  (Getty/Ivry form quoted by Green et al. 1999).")
print("Measured anchor: k = 0.039 (SEM 0.006) for repetitive tapping IOIs 325-550 ms,")
print("  23 participants (Green, Ivry & Woodruff-Pak 1999). s0 (duration-independent")
print("  term) was significantly > 0 but its value is not quoted here -> s0 scanned.")
print("ASSUMPTION: the same law governs key-down (mark) and key-up (space) durations of")
print("  30-500 ms. This is NOT established for Morse marks; it is a working hypothesis.")
for k in (0.03, 0.039, 0.06, 0.10):
    for s0 in (0.0, 5.0, 10.0):
        line = []
        for w in (15, 25, 35):
            u = dit_ms(w)
            cv_dit = math.sqrt((k * u) ** 2 + s0 ** 2) / u
            cv_dah = math.sqrt((k * 3 * u) ** 2 + s0 ** 2) / (3 * u)
            cv_wsp = math.sqrt((k * 7 * u) ** 2 + s0 ** 2) / (7 * u)
            line.append(f"{w}wpm CV dit/dah/wsp={cv_dit:.3f}/{cv_dah:.3f}/{cv_wsp:.3f}")
        print(f"k={k:.3f} s0={s0:4.1f}ms | " + " | ".join(line))
print("Reading: with s0>0 the shortest elements (dits, intra-character gaps) at high speed")
print("  carry the largest relative jitter; pure scalar timing (s0=0) gives equal CV for all.")

# ---------------------------------------------------------------------------
hdr("3. Dot/dash confusion from random jitter alone [THEORETICAL]")
print("Gaussian marks; decision threshold at 2 units (midway 1..3).  P(dit>2u) and P(dah<2u).")
print("Uses generalized Weber SD from section 2 with k and s0 below.  Ignores drift, bias,")
print("ratio compression and speed changes, which dominate real errors (see notes).")


def phi(z):
    return 0.5 * (1 + math.erf(z / math.sqrt(2)))


for k, s0 in ((0.039, 5.0), (0.10, 10.0), (0.15, 15.0), (0.25, 15.0)):
    out = []
    for w in (15, 25, 35):
        u = dit_ms(w)
        sd1 = math.sqrt((k * u) ** 2 + s0 ** 2)
        sd3 = math.sqrt((k * 3 * u) ** 2 + s0 ** 2)
        p1 = 1 - phi((2 * u - u) / sd1)
        p3 = phi((2 * u - 3 * u) / sd3)
        out.append(f"{w}wpm P(dit>2u)={p1:.2e} P(dah<2u)={p3:.2e}")
    print(f"k={k:.3f} s0={s0:4.1f}: " + " | ".join(out))

# ---------------------------------------------------------------------------
hdr("4. Bryan & Harter (1897) Table I re-tabulated [MEASURED, American Morse; OCR-checked]")
print("Ratios to each operator's own mean dot (1.00).  Columns: dash, intra-char gap (C),")
print("long intra-char gap of spaced letters (D), letter gap (E), word gap (F).")
print("Ideal scheme used by B&H: 1, 3, 1, 2, 3, 6 (sum 16).  Rows kept only where the")
print("OCR'd values add up to the printed total within 0.02 (others excluded or flagged).")
rows = {
    # name: (dash, C, D, E, F, printed_total, experience_years)
    "R.C. Brooks": (3.02, 1.18, 2.41, 2.88, 4.05, 14.54, 3),
    "G.E. Fellows": (3.47, 1.24, 3.09, 5.32, 6.76, 20.88, 5),
    "N. Harter": (2.83, 0.95, 2.31, 3.08, 6.44, 16.61, 21),
    "G.W. Dyer": (2.85, 1.09, 2.20, 2.93, 5.37, 15.44, 33),
    "G.H. Godfrey": (2.27, 0.76, 1.77, 2.02, 4.15, 11.97, 31),
    "C.L. Buchanan": (2.64, 1.02, 1.86, 2.50, 4.68, 13.70, 25),
    "L.A. Clark": (2.38, 0.70, 2.31, 2.95, 4.91, 14.25, 17),
    "Z.M. Apple": (2.45, 0.94, 1.77, 2.45, 3.58, 12.19, 5),
    "N. Green": (2.49, 0.85, 1.81, 1.92, 2.87, 10.94, 5),
    "W.H. Fogg": (2.98, 1.08, 2.40, 2.71, 3.00, 13.17, 10),
    "C.W. Goodman": (2.32, 0.87, 2.13, 2.42, 3.14, 11.88, 15),
    "E.B. Cassell": (2.61, 1.06, 2.23, 3.01, 4.12, 13.92, 18),
    "H.O. Chapman": (2.50, 0.94, 1.97, 2.87, 3.36, 12.71, 10),
}
kept = {}
print(f"{'operator':<14}{'yrs':>4}{'dash':>6}{'C':>6}{'D':>6}{'E':>6}{'F':>6}  sum-check")
for n, (b, c, d, e, f, tot, yrs) in rows.items():
    s = 1 + b + c + d + e + f
    ok = abs(s - tot) <= 0.02
    flag = "ok" if ok else f"MISMATCH (sum {s:.2f} vs printed {tot:.2f}; excluded)"
    print(f"{n:<14}{yrs:>4}{b:6.2f}{c:6.2f}{d:6.2f}{e:6.2f}{f:6.2f}  {flag}")
    if ok:
        kept[n] = (b, c, d, e, f)
for idx, lab, ideal in ((0, "dash/dot", 3), (1, "intra gap", 1), (3, "letter gap", 3), (4, "word gap", 6)):
    vals = [v[idx] for v in kept.values()]
    print(f"{lab:<11} n={len(vals)} median={statistics.median(vals):.2f} "
          f"min={min(vals):.2f} max={max(vals):.2f} (ideal {ideal})")
wl = [v[4] / v[3] for v in kept.values()]
print(f"word/letter gap ratio: median={statistics.median(wl):.2f} min={min(wl):.2f} max={max(wl):.2f} (ideal 2.0)")
print("Excluded from table: Mallotte, Guthrie (novice), Evans -- OCR columns incomplete.")

# ---------------------------------------------------------------------------
hdr("5. Bryan & Harter (1897) Table V dot variability -> SD-equivalent [DERIVED]")
print("B&H 'mean variation' = mean absolute deviation / mean.  For a normal variable")
print("SD = MAD * sqrt(pi/2) = 1.2533*MAD (ASSUMPTION: normality).")
homo = {"Mallotte(2y)": .117, "Guthrie(<1y)": .112, "Fellows(5y)": .094, "Dyer(33y)": .078,
        "Green(5y)": .075, "Buchanan(25y)": .070, "Clark(17y)": .062, "Harter(21y)": .056,
        "Brooks(3y)": .052, "Apple(5y)": .050, "Evans(10y)": .047, "Goodman(15y)": .045,
        "Chapman(10y)": .045, "Godfrey(31y)": .041, "Fogg(10y)": .034, "Cassell(18y)": .027}
for n, m in homo.items():
    print(f"  {n:<15} homotaxic MV={m:.3f} -> CV_equiv={m*math.sqrt(math.pi/2):.3f}")
print("Interpretation: same-position dot CV ~0.03-0.15 across 16 operators; B&H found it an")
print("  inverse measure of skill, while position-dependent ('inflection') variation was")
print("  0.035-0.18 and not smaller for experts.")

# ---------------------------------------------------------------------------
hdr("6. Wing-Kristofferson two-level model, keying extension [THEORETICAL + simulation]")
print("Classic: I_n = C_n + D_{n+1} - D_n ; var(I)=sC^2+2sD^2 ; rho1 = -sD^2/(sC^2+2sD^2).")


def wk_sim(mean_c, sc, sd, n=40000):
    c = [random.gauss(mean_c, sc) for _ in range(n)]
    d = [random.gauss(0, sd) for _ in range(n + 1)]
    iv = [c[i] + d[i + 1] - d[i] for i in range(n)]
    m = statistics.fmean(iv)
    v = statistics.pvariance(iv)
    cov = sum((iv[i] - m) * (iv[i + 1] - m) for i in range(n - 1)) / (n - 1)
    return v, cov / v


for sc, sd in ((10, 5), (10, 10), (5, 10), (20, 5)):
    v, r = wk_sim(240, sc, sd)
    print(f"  sC={sc:>2} sD={sd:>2} ms: analytic var={sc*sc+2*sd*sd:6.1f} rho1={-sd*sd/(sc*sc+2*sd*sd):+.3f}"
          f" | sim var={v:6.1f} rho1={r:+.3f}")
print("Keying extension (ASSUMPTION): every key press AND release is a motor event")
print("  triggered by a central timekeeper; each event has an independent motor delay")
print("  (press delays sDp, release delays sDr).  Mark_k = Tm_k + Dr_k - Dp_k ;")
print("  following space S_k = Ts_k + Dp_{k+1} - Dr_k.  Then cov(Mark_k, S_k) = -sDr^2 and")
print("  cov(S_k, Mark_{k+1}) = -sDp^2: adjacent mark/space durations anti-correlate while")
print("  onset-to-onset intervals are protected from release-delay noise.")


def keying_sim(n=40000, mark=60.0, space=60.0, sct=4.0, sdp=6.0, sdr=6.0):
    dp = [random.gauss(0, sdp) for _ in range(n + 1)]
    dr = [random.gauss(0, sdr) for _ in range(n)]
    marks = [mark + random.gauss(0, sct) + dr[k] - dp[k] for k in range(n)]
    spaces = [space + random.gauss(0, sct) + dp[k + 1] - dr[k] for k in range(n)]
    ioi = [marks[k] + spaces[k] for k in range(n)]
    def corr(a, b):
        ma, mb = statistics.fmean(a), statistics.fmean(b)
        num = sum((x - ma) * (y - mb) for x, y in zip(a, b))
        den = math.sqrt(sum((x - ma) ** 2 for x in a) * sum((y - mb) ** 2 for y in b))
        return num / den
    return (statistics.pstdev(marks), statistics.pstdev(spaces), statistics.pstdev(ioi),
            corr(marks, spaces), corr(spaces[:-1], marks[1:]))


for sdp, sdr in ((6, 6), (3, 8), (8, 3)):
    sm, ss, si, r_ms, r_sm = keying_sim(sdp=sdp, sdr=sdr)
    print(f"  sct=4 sDp={sdp} sDr={sdr}: SD mark={sm:.1f} space={ss:.1f} onset-IOI={si:.1f} ms;"
          f" corr(mark,next space)={r_ms:+.2f} corr(space,next mark)={r_sm:+.2f}")

# ---------------------------------------------------------------------------
hdr("7. QSK / T-R switching shortening and its compensation [DERIVED from quoted delays]")
print("Inputs (measured/claimed): K3 default TX DLY 8 ms (W5WVO, Elecraft list 2010, user claim);")
print("  TS-950 QSK R-T 15 ms vs T-R 3 ms -> net 12 ms lost per element (K6XX 1998, one rig).")
for lost in (8.0, 12.0):
    for w in (20, 25, 30, 35, 40, 50):
        u = dit_ms(w)
        print(f"  lost {lost:4.1f} ms @ {w:>2} WPM: dit {u:5.1f}->{u-lost:5.1f} ms ({100*lost/u:4.1f}% short);"
              f" dah {100*lost/(3*u):4.1f}% short; dah/dit ratio appears {(3*u-lost)/(u-lost):.2f};"
              f" proportional weight needed {u/(u-lost):.3f}")
print("Point (K6XX): a proportional weight fixes one speed only; a fixed-ms key compensation")
print("  (WinKeyer 0-250 ms, K3NG keying_compensation) matches a fixed switching delay.")

# ---------------------------------------------------------------------------
hdr("8. Envelope shaping vs receiver threshold: apparent mark length [THEORETICAL]")
print("ASSUMPTIONS: symmetric raised-cosine edges of full (0-100%) duration tau; the keyer")
print("  defines the 50%-to-50% length L; a receiver measures time above an AMPLITUDE")
print("  threshold a (fraction of steady amplitude), noise-free.  Then measured = L + tau")
print("  - 2*t_a, with t_a = (tau/pi)*acos(1-2a).  10-90% rise of this edge = 0.590*tau.")
for tau in (2.0, 4.0, 6.0, 8.0):
    cells = []
    for a in (0.1, 0.25, 0.5, 0.75, 0.9):
        ta = tau / math.pi * math.acos(1 - 2 * a)
        cells.append(f"a={a:.2f}:{tau - 2*ta:+5.2f}ms")
    print(f"  tau={tau:3.1f} ms  " + "  ".join(cells))
print("  Power-domain detector threshold p corresponds to amplitude a = sqrt(p).")
print("  Relative error for a 30 ms dit (40 WPM) at a=0.1, tau=8 ms: "
      f"{100*(8 - 2*8/math.pi*math.acos(0.8))/30:+.1f}% ; for a 3-unit dah the absolute error is identical.")
print("Asymmetric single-pole edges (rise time const Tr, fall Tf), threshold a:")
print("  measured - keyed = Tf*ln(1/a) - Tr*ln(1/(1-a)).  Equal Tr=Tf: zero only at a=0.5.")
for tr, tf in ((1.0, 1.0), (0.35, 1.7), (1.7, 0.35)):
    cells = []
    for a in (0.1, 0.5, 0.9):
        cells.append(f"a={a}:{tf*math.log(1/a) - tr*math.log(1/(1-a)):+5.2f}ms")
    print(f"  Tr={tr} Tf={tf} ms  " + "  ".join(cells))
print("  (Tr=0.35, Tf=1.7 ms roughly mimics 10-90% times of 0.8 / ~4 ms reported for one QRP rig")
print("   by ARRL Lab, ASSUMING single-pole edges, which the lab did not state.)")

# ---------------------------------------------------------------------------
hdr("9. Remote-keying event quantization (DL4YHF byte format) [DERIVED]")
print("Documented encoding: wait 0-31 ms in 1 ms steps; 32-156 ms in 4 ms steps; 157-1165 ms")
print("  in 16 ms steps; input polling ~2 ms.  Rounding rule not documented -> worst case")
print("  error taken as one full step (truncation) and half-step (rounding).")


def step(ms):
    return 1 if ms < 32 else (4 if ms <= 156 else 16)


for w in (15, 20, 25, 30, 40):
    u = dit_ms(w)
    cells = []
    for lab, mult in (("dit", 1), ("dah", 3), ("lsp", 3), ("wsp", 7)):
        t = mult * u
        st = step(t)
        cells.append(f"{lab} {t:5.0f}ms step {st:>2} (+-{100*st/2/t:4.1f}%..{100*st/t:4.1f}%)")
    print(f"  {w:>2} WPM: " + "; ".join(cells))

# ---------------------------------------------------------------------------
hdr("10. Farnsworth spacing per ARRL standard (Bloom 1990) [DEFINITIONAL arithmetic]")
print("t_a = (60c - 37.2s)/(s c) s added per 50-unit word; t_c = 3 t_a/19 per letter gap;")
print("t_w = 7 t_a/19 per word gap; characters at c WPM (ARRL used c = 18).")
for s, c in ((5, 18), (10, 18), (13, 18), (15, 18), (15, 20), (20, 25)):
    u = 1.2 / c
    ta = (60 * c - 37.2 * s) / (s * c)
    tc, tw = 3 * ta / 19, 7 * ta / 19
    print(f"  {s:>2}/{c:<2}: unit {1000*u:5.1f} ms; letter gap {1000*(3*u+tc):6.0f} ms = {(3*u+tc)/u:5.1f} units;"
          f" word gap {1000*(7*u+tw):6.0f} ms = {(7*u+tw)/u:5.1f} units")

# ---------------------------------------------------------------------------
hdr("11. Electronic keyer weighting / ratio arithmetic [from source code / datasheets]")
print("K3NG (k3ng_keyer.ino send_dit/send_dah): with weighting w (50=normal), ratio R,")
print("  key-compensation kc ms: dit mark = (w/50) u + kc ; gap after dit = (2 - w/50) u - kc ;")
print("  dah mark = R (w/50) u + kc ; gap after dah = (4 - 3 w/50) u - kc.")
for w in (40, 50, 60):
    for R in (2.5, 3.0, 3.5):
        dm, dg = w / 50, 2 - w / 50
        am, ag = R * w / 50, 4 - 3 * w / 50
        print(f"  w={w} R={R}: dit {dm:.2f}+{dg:.2f}={dm+dg:.2f} u; dah {am:.2f}+{ag:.2f}={am+ag:.2f} u;"
              f" apparent mark ratio {am/dm:.2f}")
print("  -> K3NG weighting is multiplicative (dah extension = 3x dit extension); ratio != 3")
print("     changes the dah's onset period.  WK3: DAH/DIT = 3*(nn/50), nn 33..66 -> 1.98..3.96;")
print("     weighting 10-90% with added key time subtracted from spacing (datasheet formula")
print("     as printed is garbled).  K3NG QLF option: dit x U(0.75,1.25), dah x U(1.00,2.00).")
print("Kenwood TS-990S AUTO weight (manual p.98): 4-24 WPM 1:2.8, 25-44 1:3.0, 45-60 1:3.2;")
print("  'reverse' 1:3.2/3.0/2.8.  Icom IC-7300 ratio 1:1:2.8..4.5 (default 3.0); Yaesu FTDX10")
print("  CW WEIGHT 2.5..4.5 (default 3.0).  K3NG optional dynamic ratio 3.0 @<=30 -> 2.4 @>=70 WPM.")

# ---------------------------------------------------------------------------
hdr("12. Iambic memory windows (ms) [DERIVED from keyer documentation]")
print("WK3 paddle switchpoint: memory armed after (SP*dit/50); default SP=50 -> 1 dit.")
print("CMOS Super Keyer timing (K3NG default 33%): dit memory ignored for first 33% of a dah mark.")
for w in (15, 20, 25, 30, 40, 50):
    u = dit_ms(w)
    print(f"  {w:>2} WPM: dit+gap {2*u:5.1f} ms; dah+gap {4*u:5.1f} ms; SP50 arm delay {u:5.1f} ms;"
          f" SP35 {0.7*u:5.1f} ms; CMOS dit-memory dead time {0.33*3*u:5.1f} ms")
print("Emm (N1FN 2004) figures: dit+space ~0.5 s @5 WPM, ~0.1 s @20, ~60 ms @40 (cf. 480/120/60).")

# ---------------------------------------------------------------------------
hdr("13. Bug: mechanical dit rate vs manual dashes -> ratio distortion [THEORETICAL]")
print("ASSUMPTIONS: bug dits run at the pendulum rate (equivalent speed Wd); dashes and")
print("  spaces follow the operator's intended slower overall speed Wo at the ideal 3 units.")
print("  W7IS (2018/2020 blog): speed keys not designed <20 WPM, ~12 WPM achievable.")
for wo in (10, 13, 15, 20):
    for wd in (15, 20, 25):
        if wd < wo:
            continue
        r = 3 * dit_ms(wo) / dit_ms(wd)
        print(f"  operator {wo:>2} WPM, pendulum {wd:>2} WPM-equivalent: dash/dot = {r:.2f}; "
              f"letter gap/dot = {3*dit_ms(wo)/dit_ms(wd):.2f}")
print("N1EA radio bug setting: dot:space within a dit train ~1.5-1.67:1 (claim) ->")
for ratio in (1.0, 1.5, 1.67):
    m = 2 * ratio / (1 + ratio)
    print(f"  dot:space {ratio:.2f}:1 -> dit mark {m:.2f} u, gap {2-m:.2f} u (period 2 u assumed)")
