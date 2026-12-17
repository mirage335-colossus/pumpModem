#!/usr/bin/env python3
"""70-mode_efficiency.py -- THEORETICAL / DERIVED spectral- and energy-efficiency comparison
of hand-copy-era CW (Morse), PSK31, RTTY and FT8, for research note 70.

Everything printed here is theoretical or derived from cited thresholds; nothing is an
on-air measurement. Stdlib only (no numpy). Deterministic (fixed RNG seeds).

Part A  PARIS timing: WPM -> unit (dot) rate, characters/s, information rate under
        stated per-character entropy assumptions.
Part B  Simulated 99 % occupied bandwidth (ITU-R definition: 0.5 % of mean power below
        the lower and above the upper limit) of on-off keyed Morse with raised-cosine
        edges of full (0-100 %) transition time tau (edge = 0.5(1-cos(pi t/tau)),
        centred on the element boundary), and of PSK31 with cosine-shaped phase
        reversals.  The 99 % OBW of on-off keying is sensitive to where the 0.5 % tails
        fall among spectral lobes, so it is not strictly monotonic in speed or tau.
Part C  Spectral efficiency (bit/s/Hz) and Eb/N0 implied by published threshold SNRs.

Assumptions (labelled, see research note 70 for sources):
  * PARIS convention: one word = 50 dot units = 5 letters + word space ("PARIS ").
    unit rate = WPM*50/60 = WPM/1.2 per second.  Characters per word = 6 (incl. space).
  * Per-character information: H1 = 4.1 bit (first-order English letter entropy incl.
    space, Shannon 1951 F1 ~ 4.03-4.14 bit); H_lm ~ 1.3 bit (long-range English
    redundancy; Shannon's 1951 bounds ~0.6-1.3 bit).  Ham CW content (calls, numbers,
    abbreviations) differs; both are bounds for illustration only.
  * Letter frequencies used only to generate representative keying patterns
    (approximate textbook English frequencies; exact values are immaterial to OBW).
  * PSK31: 31.25 Bd; Varicode mean 6.5 bit/char incl. '00' gap (G3PLX); random
    Varicode-like codewords (start/end with 1, no internal 00) are used for the
    spectrum, not the real table.
  * FT8: 77 information bits per 79-symbol, 12.64 s transmission in ~50 Hz
    (Franke, Somerville & Taylor 2020); 15 s T/R slot.
  * RTTY: 45.45 Bd ITA2, 7.5 units/char (1 start, 5 data, 1.5 stop), ~250 Hz occupied.
  * SNR thresholds are quoted in a 2500 Hz reference noise bandwidth; Eb/N0 =
    SNR_2500 + 10log10(2500 / R) with R the information rate during transmission.
    For CW, published SNRs refer to key-down (peak) power; average power over PARIS
    text is 22/50 = 44 % of peak (-3.57 dB).  Both bases are printed.
Usage: python3 -I 70-mode_efficiency.py > 70-mode_efficiency.out.txt
"""
import cmath
import math
import random

# ---------------------------------------------------------------- Morse table
MORSE = {
    'A': '.-', 'B': '-...', 'C': '-.-.', 'D': '-..', 'E': '.', 'F': '..-.', 'G': '--.',
    'H': '....', 'I': '..', 'J': '.---', 'K': '-.-', 'L': '.-..', 'M': '--', 'N': '-.',
    'O': '---', 'P': '.--.', 'Q': '--.-', 'R': '.-.', 'S': '...', 'T': '-', 'U': '..-',
    'V': '...-', 'W': '.--', 'X': '-..-', 'Y': '-.--', 'Z': '--..',
}
# approximate English letter frequencies (percent); used only to make keying patterns
FREQ = {
    'E': 12.7, 'T': 9.1, 'A': 8.2, 'O': 7.5, 'I': 7.0, 'N': 6.7, 'S': 6.3, 'H': 6.1,
    'R': 6.0, 'D': 4.3, 'L': 4.0, 'C': 2.8, 'U': 2.8, 'M': 2.4, 'W': 2.4, 'F': 2.2,
    'G': 2.0, 'Y': 2.0, 'P': 1.9, 'B': 1.5, 'V': 1.0, 'K': 0.8, 'J': 0.15, 'X': 0.15,
    'Q': 0.1, 'Z': 0.07,
}


def paris_units(word):
    """Dot units of a word including the trailing 7-unit word space."""
    units = 0
    for i, ch in enumerate(word):
        code = MORSE[ch]
        units += sum(1 if s == '.' else 3 for s in code) + (len(code) - 1)
        units += 3 if i < len(word) - 1 else 7
    return units


def keyed_units(rng, n_words):
    """List of (on/off, units) runs for random English-like words."""
    letters = list(FREQ)
    weights = [FREQ[c] for c in letters]
    runs = []
    for _ in range(n_words):
        wl = max(1, min(10, int(round(rng.gauss(4.5, 2.0)))))
        word = rng.choices(letters, weights, k=wl)
        for i, ch in enumerate(word):
            code = MORSE[ch]
            for j, s in enumerate(code):
                runs.append((1, 1 if s == '.' else 3))
                if j < len(code) - 1:
                    runs.append((0, 1))
            runs.append((0, 3 if i < len(word) - 1 else 7))
    return runs


def fft(a):
    """In-place iterative radix-2 FFT of a list of complex numbers."""
    n = len(a)
    j = 0
    for i in range(1, n):
        bit = n >> 1
        while j & bit:
            j ^= bit
            bit >>= 1
        j |= bit
        if i < j:
            a[i], a[j] = a[j], a[i]
    length = 2
    while length <= n:
        w = cmath.exp(-2j * math.pi / length)
        half = length // 2
        for start in range(0, n, length):
            wk = 1 + 0j
            for k in range(start, start + half):
                u = a[k]
                v = a[k + half] * wk
                a[k] = u + v
                a[k + half] = u - v
                wk *= w
        length <<= 1
    return a


def welch_psd(x, nseg):
    n = nseg
    win = [0.5 - 0.5 * math.cos(2 * math.pi * i / n) for i in range(n)]
    acc = [0.0] * n
    count = 0
    step = n // 2
    for s in range(0, len(x) - n + 1, step):
        seg = [complex(x[s + i] * win[i], 0.0) for i in range(n)]
        sp = fft(seg)
        for i in range(n):
            acc[i] += abs(sp[i]) ** 2
        count += 1
    return [v / count for v in acc]


def obw(psd, fs, frac=0.99):
    """Two-sided occupied bandwidth (Hz) and power fraction within +-50 Hz."""
    n = len(psd)
    # reorder to frequencies -fs/2 .. fs/2
    order = list(range(n // 2, n)) + list(range(0, n // 2))
    p = [psd[i] for i in order]
    freqs = [((i if i < n // 2 else i - n) * fs / n) for i in order]
    tot = sum(p)
    lo_t, hi_t = (1 - frac) / 2 * tot, (1 + frac) / 2 * tot
    c = 0.0
    flo = fhi = None
    for f, v in zip(freqs, p):
        c_prev = c
        c += v
        if flo is None and c >= lo_t:
            flo = f
        if fhi is None and c >= hi_t:
            fhi = f
            break
    in100 = sum(v for f, v in zip(freqs, p) if abs(f) <= 50.0) / tot
    return fhi - flo + fs / n, in100


def cw_envelope(wpm, rise_s, fs, seconds, seed):
    rng = random.Random(seed)
    unit = 1.2 / wpm
    runs = keyed_units(rng, int(seconds / (unit * 50) * 1.3) + 5)
    # element boundaries in time
    edges = []
    t = 0.0
    state = 0
    for on, u in runs:
        if on != state:
            edges.append((t, on))
            state = on
        t += u * unit
    nsamp = int(seconds * fs)
    x = [0.0] * nsamp
    # build envelope sample by sample using the next/previous edge
    ei = 0
    level = 0.0
    for i in range(nsamp):
        ts = i / fs
        while ei < len(edges) and edges[ei][0] + rise_s / 2 <= ts:
            level = float(edges[ei][1])
            ei += 1
        val = level
        if ei < len(edges) and rise_s > 0:
            te, to = edges[ei]
            if te - rise_s / 2 < ts < te + rise_s / 2:
                ph = (ts - (te - rise_s / 2)) / rise_s
                ramp = 0.5 * (1 - math.cos(math.pi * ph))
                val = ramp if to == 1 else 1.0 - ramp
        elif ei < len(edges) and rise_s == 0 and edges[ei][0] <= ts:
            val = float(edges[ei][1])
        x[i] = val
    return x


def psk31_baseband(fs, seconds, seed):
    rng = random.Random(seed)
    tb = 1 / 31.25
    nbits = int(seconds / tb) + 2
    bits = []
    while len(bits) < nbits:
        # random Varicode-like codeword: starts/ends with 1, no internal '00', mean ~4.5 bits
        L = max(1, min(10, int(round(rng.gauss(4.5, 1.8)))))
        code = [1]
        while len(code) < L - 1:
            b = rng.random() < 0.6
            if not b and code[-1] == 0:
                b = True
            code.append(1 if b else 0)
        if L > 1:
            code.append(1)
        bits.extend(code + [0, 0])
    x = []
    sym = 1.0
    nps = int(round(tb * fs))
    for b in bits[:nbits]:
        if b == 0:   # phase reversal with cosine amplitude shaping
            for k in range(nps):
                x.append(sym * math.cos(math.pi * k / nps))
            sym = -sym
        else:
            x.extend([sym] * nps)
    return x[: int(seconds * fs)]


def main():
    print("70-mode_efficiency.py -- THEORETICAL/DERIVED; see header for assumptions")
    print()
    print("Part A. PARIS timing (theoretical)")
    print("  check: PARIS = %d units incl. word space (convention 50)" % paris_units("PARIS"))
    print("  WPM  unit_ms  units/s  chars/s  bit/s@4.1b/char  bit/s@1.3b/char  ITU_Bn(K=3)  ITU_Bn(K=5)")
    for w in (5, 7, 10, 13, 15, 18, 20, 22, 25, 28, 30, 35, 40):
        u = w / 1.2
        cps = w * 6 / 60.0
        print("  %3d  %7.1f  %7.2f  %7.2f  %15.2f  %15.2f  %10.0fHz  %10.0fHz"
              % (w, 1200.0 / w, u, cps, cps * 4.1, cps * 1.3, 3 * u, 5 * u))
    print("  (ITU-R SM.1138 uses B = 20 Bd for 25 WPM, Bn = 5*20 = 100 Hz, designator 100HA1AAN)")
    print()

    print("Part B. Simulated 99% occupied bandwidth (theoretical, AWGN-free keying spectra)")
    fs = 2000.0
    seconds = 140.0
    nseg = 8192
    print("  fs=%.0f Hz, %.0f s of random English-like text per case, Welch Hann %d-pt (%.2f Hz bins)"
          % (fs, seconds, nseg, fs / nseg))
    print("  Mode                     99%OBW_Hz (seed1 / seed2)   power within +-50 Hz (seed1 / seed2)")
    print("  (same random text for every speed within a seed; two text seeds show text sensitivity)")
    for wpm in (20, 25, 30):
        for rise_ms in (0.0, 2.0, 5.0, 8.0):
            vals = []
            for seed in (1234, 5678):
                x = cw_envelope(wpm, rise_ms / 1000.0, fs, seconds, seed=seed)
                psd = welch_psd(x, nseg)
                vals.append(obw(psd, fs))
            tag = "hard keying" if rise_ms == 0 else "RC edge %.0f ms" % rise_ms
            print("  CW %2d WPM %-16s %7.1f / %7.1f   %8.4f / %8.4f"
                  % (wpm, tag, vals[0][0], vals[1][0], vals[0][1], vals[1][1]))
    x = psk31_baseband(fs, seconds, seed=31)
    psd = welch_psd(x, nseg)
    bw, in100 = obw(psd, fs)
    print("  PSK31 (cosine reversals, Varicode-like random bits) %7.1f   %8.4f" % (bw, in100))
    print("  note: hard-keying OBW is limited by fs/2 aliasing and is indicative only")
    print()

    print("Part C. Spectral and energy efficiency implied by cited thresholds (derived)")
    print("  Shannon bound: Eb/N0 >= (2^eta - 1)/eta; at eta->0, -1.59 dB")
    rows = []
    # name, info rate during tx (bit/s), bandwidth (Hz), SNR2500 (dB), peak/avg note, duty dB
    cw25 = 25 * 6 / 60.0 * 4.1
    cw12 = 12 * 6 / 60.0 * 4.1
    rows.append(("CW 25 WPM, 4.1 b/char, Bn 100 Hz; human -15 dB (KX4Z table)", cw25, 100.0, -15.0, -3.57))
    rows.append(("CW 25 WPM, 4.1 b/char, Bn 100 Hz; human -12 dB (K9LA own test)", cw25, 100.0, -12.0, -3.57))
    rows.append(("CW 25 WPM, 95% random groups theory 9.2 dB in 100 Hz (Siwiak&Pontius)", cw25, 100.0, 9.2 - 10 * math.log10(2500 / 100.0), -3.57))
    rows.append(("CW ZRO by ear -18 dB at 10 WPM x3 repeats, 0.54 b/s eff. (PA3FWM/W2RS), Bn 42 Hz", 0.54, 42.0, -18.0, -3.57))
    rows.append(("CW 12 WPM, 4.1 b/char, machine (RSCW) -12 dB (PA3FWM), Bn 50 Hz", cw12, 50.0, -12.0, -3.57))
    psk_cps = 31.25 / 6.5
    rows.append(("PSK31 -10 dB, info 4.1 b/char (4.81 char/s), 62.5 Hz", psk_cps * 4.1, 62.5, -10.0, 0.0))
    rows.append(("PSK31 -10 dB, raw 31.25 channel bit/s, 62.5 Hz", 31.25, 62.5, -10.0, 0.0))
    rtty_cps = 45.45 / 7.5
    rows.append(("RTTY 45.45 Bd -5 dB (PA3FWM), 4.1 b/char, 250 Hz", rtty_cps * 4.1, 250.0, -5.0, 0.0))
    rows.append(("FT8 -20.8 dB AWGN no-AP (Franke et al. 2020), 77 b/12.64 s, 50 Hz", 77 / 12.64, 50.0, -20.8, 0.0))
    rows.append(("FT8 per 15 s slot (77 b/15 s), 50 Hz, same threshold", 77 / 15.0, 50.0, -20.8, 0.0))
    print("  %-78s %8s %8s %8s %10s %10s" % ("case", "R_b/s", "B_Hz", "b/s/Hz", "Eb/N0pk", "Eb/N0avg"))
    for name, r, b, snr, duty in rows:
        ebn0 = snr + 10 * math.log10(2500.0 / r)
        print("  %-78s %8.2f %8.1f %8.3f %9.1fdB %9.1fdB" % (name, r, b, r / b, ebn0, ebn0 + duty))
    print("  Eb/N0pk: energy per bit at key-down/peak power (what a PEP-limited transmitter")
    print("  controls); Eb/N0avg adds CW's 44 % PARIS duty factor (-3.57 dB); constant-envelope")
    print("  FT8/RTTY and PSK31 (avg ~75 % PEP, -1.2 dB; not applied) treated as avg = peak here.")
    for eta in (0.1, 0.3, 0.5):
        print("  Shannon minimum Eb/N0 at eta=%.1f b/s/Hz: %.2f dB" % (eta, 10 * math.log10((2 ** eta - 1) / eta)))


if __name__ == "__main__":
    main()
